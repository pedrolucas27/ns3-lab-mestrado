#include "circuit-breaker-gateway.h"

#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("CircuitBreakerGateway");

CircuitBreakerGateway::CircuitBreakerGateway(
    Ptr<Node> node,
    std::vector<Ptr<CameraSystem>>& camera_systems,
    Ptr<CircuitBreaker> circuit_breaker,
    double camera_timeout
):
    m_node(node),
    m_camera_systems(camera_systems),
    m_circuit_breaker(circuit_breaker),
    m_camera_timeout(camera_timeout),
    m_next_forward_id(0)
{}

void CircuitBreakerGateway::start() {
    TypeId tid = UdpSocketFactory::GetTypeId();

    for (int i = 0; i < m_camera_systems.size(); ++i) {
        Ptr<Socket> socket = Socket::CreateSocket(m_node, tid);
        socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), GATEWAY_BASE_PORT + i));
        socket->SetRecvCallback(MakeCallback(&CircuitBreakerGateway::handle_request, this));
        m_server_sockets.push_back(socket);
        m_camera_addresses.push_back(m_camera_systems[i]->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal());
    }

    m_client_socket = Socket::CreateSocket(m_node, tid);
    m_client_socket->Bind();
    m_client_socket->SetRecvCallback(MakeCallback(&CircuitBreakerGateway::handle_response, this));
}

void CircuitBreakerGateway::stop() {
    for (auto& entry : m_forwards) Simulator::Cancel(entry.second.timeout);
    m_forwards.clear();

    for (auto& socket : m_server_sockets) {
        socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        socket->Close();
    }
    if (m_client_socket) {
        m_client_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_client_socket->Close();
    }
}

void CircuitBreakerGateway::handle_request(Ptr<Socket> socket) {
    int camera = 0;
    while (m_server_sockets[camera] != socket) camera++;

    Ptr<Packet> packet;
    Address from;
    while ((packet = socket->RecvFrom(from))) {
        proto::Request request;
        if (!proto::Request::parse(proto::from_packet(packet), request)) continue;

        Forward forward{camera, request.request_id, from, socket, EventId()};

        if (!m_circuit_breaker->allow_request()) {
            fail(forward, FailureCause::OPEN_CIRCUIT);
            continue;
        }

        int forward_id = ++m_next_forward_id;
        m_client_socket->SendTo(proto::to_packet(proto::Request(forward_id).serialize()), 0,
            InetSocketAddress(m_camera_addresses[camera], CameraSystem::CAMERA_SERVER_PORT));

        forward.timeout = Simulator::Schedule(Seconds(m_camera_timeout),
            &CircuitBreakerGateway::on_timeout, this, forward_id);
        m_forwards[forward_id] = forward;
    }
}

void CircuitBreakerGateway::handle_response(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;
    while ((packet = socket->RecvFrom(from))) {
        proto::CameraReply camera_reply;
        if (!proto::CameraReply::parse(proto::from_packet(packet), camera_reply)) continue;

        auto it = m_forwards.find(camera_reply.request_id);
        if (it == m_forwards.end()) continue;   // Chegou depois do timeout.

        Forward forward = it->second;
        m_forwards.erase(it);
        Simulator::Cancel(forward.timeout);

        if (!camera_reply.success) {
            fail(forward, FailureCause::REFUSED);
            continue;
        }

        m_circuit_breaker->on_success(m_camera_systems[forward.camera]->get_camera_id(), camera_reply);
        reply(forward, camera_reply);
    }
}

void CircuitBreakerGateway::on_timeout(int forward_id) {
    auto it = m_forwards.find(forward_id);
    if (it == m_forwards.end()) return;

    Forward forward = it->second;
    m_forwards.erase(it);
    fail(forward, FailureCause::TIMEOUT);
}

void CircuitBreakerGateway::fail(const Forward& forward, FailureCause cause) {
    if (m_metrics && cause == FailureCause::OPEN_CIRCUIT)
        m_metrics->on_open_circuit_call(forward.iss_request_id);
    if (m_metrics && cause == FailureCause::TIMEOUT)
        m_metrics->on_timeout_call(forward.iss_request_id);

    const std::string camera_id = m_camera_systems[forward.camera]->get_camera_id();

    proto::CameraReply out;
    if (!m_circuit_breaker->on_failure(FallbackContext{camera_id, cause, forward.iss_request_id}, out)) {
        out = proto::CameraReply();   // Sem resposta substituta: devolve a falha ao ISS.
        NS_LOG_INFO("GW: falha em " << camera_id << " (causa " << static_cast<int>(cause) << ") devolvida ao ISS.");
    }
    reply(forward, out);
}

void CircuitBreakerGateway::reply(const Forward& forward, proto::CameraReply camera_reply) {
    camera_reply.request_id = forward.iss_request_id;
    forward.server_socket->SendTo(proto::to_packet(camera_reply.serialize()), 0, forward.iss_address);
}

} // namespace ns3
