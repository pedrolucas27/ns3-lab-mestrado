#include "integrated-surveillance-system.h"
#include "circuit-breaker-gateway.h"

#include "ns3/assert.h"
#include "ns3/fatal-error.h"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"

#include <memory>
#include <random>
#include <utility>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("IntegratedSurveillanceSystem");

IntegratedSurveillanceSystem::IntegratedSurveillanceSystem(
    Ptr<Node> node,
    BreakerDeployment breaker_deployment
)
    : m_node(node),
    m_breaker_deployment(breaker_deployment)
{}

void IntegratedSurveillanceSystem::set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker){
    m_circuit_breaker = circuit_breaker;
}

void IntegratedSurveillanceSystem::set_camera_caller(Ptr<CameraCallService> camera_caller){
    m_camera_caller = camera_caller;
}

void IntegratedSurveillanceSystem::set_gateway(Ptr<CircuitBreakerGateway> cb_gateway, Time timeout){
    m_cb_gateway = cb_gateway;
    m_gateway_timeout = timeout;
}

// Sorteia uma câmera que simula a detecção de presença do morador e devolve o cômodo dela.
std::string simulate_location(const std::vector<proto::CameraReply>& cameras_replies){
    if (cameras_replies.empty()) return "";

    static thread_local std::mt19937 gen{std::random_device{}()};
    std::uniform_int_distribution<int> comodo(0, static_cast<int>(cameras_replies.size()) - 1);
    return cameras_replies[comodo(gen)].location;
}

void IntegratedSurveillanceSystem::start() {
    m_server_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_server_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), ISS_SERVER_PORT));
    m_server_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_ees_request, this));

    if(BreakerDeployment::GATEWAY_NODE == m_breaker_deployment){
        // Cria um socket cliente no ISS para estabelecer a comunicação com o Gateway.
        m_gateway_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
        m_gateway_socket->Bind();
        m_gateway_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_gateway_response, this));
    }

    if(BreakerDeployment::NONE == m_breaker_deployment) m_camera_caller->start();

    if (BreakerDeployment::CALLER_NODE == m_breaker_deployment) m_circuit_breaker->start();
}

void IntegratedSurveillanceSystem::stop(){
    if(BreakerDeployment::GATEWAY_NODE == m_breaker_deployment){
        for (auto& entry : m_gateway_calls) Simulator::Cancel(entry.second.timeout);
        m_gateway_calls.clear();

        m_gateway_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_gateway_socket->Close();
    }

    if(BreakerDeployment::NONE == m_breaker_deployment) m_camera_caller->stop();
    
    if (BreakerDeployment::CALLER_NODE == m_breaker_deployment) m_circuit_breaker->stop();

    m_server_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
    m_server_socket->Close();
}

void IntegratedSurveillanceSystem::handle_ees_request(Ptr<Socket> socket){
    Ptr<Packet> packet; // Datagrama recebido do EES.
    Address from;       // Endereço EES.

    while ((packet = socket->RecvFrom(from))){
        proto::Request request; // Pedido desserializado.
        if (!proto::Request::parse(proto::from_packet(packet), request)){ continue; }

        request_images(request.request_id, from);
    }
}

void IntegratedSurveillanceSystem::request_images(int ees_request_id, const Address& ees_address){
    // Callback invocado quando o resultado das câmeras está pronto (não usado no cenário com gateway).
    ImagesCallback on_reply = [this, ees_address](const CameraSetReply& result) {
        reply_to_ees(ees_address, result);
    };

    switch (m_breaker_deployment){
        case BreakerDeployment::NONE:           // Sem CB: o ISS consulta as câmeras diretamente.
            request_images_directly(ees_request_id, std::move(on_reply));
            break;
        case BreakerDeployment::CALLER_NODE:    // CB no ISS: as chamadas passam pelo circuito local.
            m_circuit_breaker->request_images(ees_request_id, std::move(on_reply));
            break;
        case BreakerDeployment::GATEWAY_NODE:   // CB no gateway: o resultado volta pela rede, em handle_gateway_response.
            request_images_gateway(ees_request_id, ees_address);
            break;
        default:
            NS_FATAL_ERROR("ISS: implantação do CB desconhecida.");
    }
}

void IntegratedSurveillanceSystem::request_images_directly(int ees_request_id, ImagesCallback on_reply){
    const int camera_count = m_camera_caller->target_count();
    auto pending = std::make_shared<PendingImageRequest>(ees_request_id, camera_count, std::move(on_reply));
    for (int i = 0; i < camera_count; ++i){
        m_camera_caller->request_image(i, [pending, i](bool timed_out, const proto::CameraReply& reply){
            pending->add_result(i, timed_out || !reply.success, reply);
        });
    }
}

void IntegratedSurveillanceSystem::request_images_gateway(int ees_request_id, const Address& ees_address){
    const Ipv4Address gateway_address = m_cb_gateway->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal();

    m_gateway_socket->SendTo(proto::to_packet(proto::Request(ees_request_id).serialize()), 0, InetSocketAddress(gateway_address, CircuitBreakerGateway::GATEWAY_SERVER_PORT));

    PendingGatewayCall pending;
    pending.ees_address = ees_address;
    pending.timeout = Simulator::Schedule(m_gateway_timeout, &IntegratedSurveillanceSystem::on_gateway_timeout, this, ees_request_id);
    
    m_gateway_calls[ees_request_id] = pending;
}

void IntegratedSurveillanceSystem::handle_gateway_response(Ptr<Socket> socket){
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))){
        CameraSetReply reply;
        if (!CameraSetReply::parse(proto::from_packet(packet), reply)){ continue; }

        auto it = m_gateway_calls.find(reply.request_id);
        if (it == m_gateway_calls.end()) continue;

        Simulator::Cancel(it->second.timeout);
        const Address ees_address = it->second.ees_address;
        m_gateway_calls.erase(it);

        reply_to_ees(ees_address, reply);
    }
}

void IntegratedSurveillanceSystem::on_gateway_timeout(int ees_request_id){
    auto it = m_gateway_calls.find(ees_request_id);
    NS_ASSERT(it != m_gateway_calls.end());

    const Address ees_address = it->second.ees_address;
    m_gateway_calls.erase(it);

    CameraSetReply failure; // Sem resposta do gateway: falha, sem dados das câmeras.
    failure.request_id = ees_request_id;
    failure.success = false;
    reply_to_ees(ees_address, failure);
}

void IntegratedSurveillanceSystem::reply_to_ees(const Address& ees_address, const CameraSetReply& result){
    const std::string location = (result.success || result.degraded) ? simulate_location(result.replies) : "";
    const proto::LocationResult reply {result.request_id, result.success, result.degraded, location};

    m_server_socket->SendTo(proto::to_packet(reply.serialize()), 0, ees_address);
}

Ptr<Node> IntegratedSurveillanceSystem::get_node() const {
    return m_node;
}

} // namespace ns3