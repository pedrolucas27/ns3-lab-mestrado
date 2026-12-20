#include "circuit-breaker-gateway.h"

#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"
#include "ns3/log.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("CircuitBreakerGateway");

CircuitBreakerGateway::CircuitBreakerGateway(
    Ptr<Node> node,
    Ptr<CircuitBreaker> circuit_breaker
):
    m_node(node),
    m_circuit_breaker(circuit_breaker)
{}

void CircuitBreakerGateway::start() {
    m_circuit_breaker->start();

    m_server_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_server_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), GATEWAY_SERVER_PORT));
    m_server_socket->SetRecvCallback(MakeCallback(&CircuitBreakerGateway::handle_request, this));
}

void CircuitBreakerGateway::stop() {
    m_circuit_breaker->stop();

    if (m_server_socket) {
        m_server_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_server_socket->Close();
    }
}

void CircuitBreakerGateway::handle_request(Ptr<Socket> socket) {
    Ptr<Packet> packet; // Datagrama recebido do ISS.
    Address from;       // Remetente, para onde o resultado do ciclo volta.

    while ((packet = socket->RecvFrom(from))) {
        proto::Request request;
        if (!proto::Request::parse(proto::from_packet(packet), request)) {
            NS_LOG_WARN("Gateway: requisição malformada do ISS. Descartada.");
            continue;
        }

        NS_LOG_INFO("Gateway: req=" << request.request_id << " recebida do ISS.");

        // O CB executa o ciclo de câmeras; o resultado é devolvido ao ISS.
        m_circuit_breaker->call(request.request_id, [this, from](const CameraSetReply& result) {
            proto::GatewayReply reply;
            reply.request_id = result.request_id;
            reply.success = result.success;
            reply.degraded = result.degraded;

            for (const proto::CameraReply& camera_reply : result.replies) {
                reply.locations.push_back(camera_reply.location);
            }

            NS_LOG_INFO("Gateway: req=" << reply.request_id << " success=" << reply.success << (reply.degraded ? " (degradado)" : ""));

            m_server_socket->SendTo(proto::to_packet(reply.serialize()), 0, from);
        });
    }
}

Ptr<Node> CircuitBreakerGateway::get_node() const {
    return m_node;
}

} // namespace ns3
