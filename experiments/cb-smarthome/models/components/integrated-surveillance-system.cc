#include "integrated-surveillance-system.h"
#include "circuit-breaker-gateway.h"

#include "ns3/assert.h"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"

#include <random>
#include <utility>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("IntegratedSurveillanceSystem");

IntegratedSurveillanceSystem::IntegratedSurveillanceSystem(
    Ptr<Node> node,
    BreakerDeployment breaker_deployment
)
    : m_node(node),
    m_breaker_deployment(breaker_deployment),
    m_next_cycle_id(0)
{}

void IntegratedSurveillanceSystem::set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker){
    m_circuit_breaker = circuit_breaker;
}

void IntegratedSurveillanceSystem::set_camera_caller(Ptr<RemoteCallService> camera_caller){
    m_camera_caller = camera_caller;
}

void IntegratedSurveillanceSystem::set_gateway(Ptr<CircuitBreakerGateway> cb_gateway, Time timeout){
    m_cb_gateway = cb_gateway;
    m_gateway_timeout = timeout;
}

// Sorteia a câmera que "viu" o morador e devolve o cômodo dela.
std::string simulate_location(const std::vector<proto::CameraReply>& cameras_replies){
    if (cameras_replies.empty()) return "not detected";

    static thread_local std::mt19937 gen{std::random_device{}()};
    std::uniform_int_distribution<int> comodo(0, static_cast<int>(cameras_replies.size()) - 1);
    return cameras_replies[comodo(gen)].location;
}

void IntegratedSurveillanceSystem::start() {
    m_server_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_server_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), ISS_SERVER_PORT));
    m_server_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_request, this));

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

    m_cycles.clear();

    m_server_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
    m_server_socket->Close();
}

void IntegratedSurveillanceSystem::handle_request(Ptr<Socket> socket){
    Ptr<Packet> packet; // Datagrama recebido do EES.
    Address from;       // Remetente, usado para devolver a resposta.

    while ((packet = socket->RecvFrom(from))){
        proto::Request request; // Pedido desserializado.
        if (!proto::Request::parse(proto::from_packet(packet), request)){
            NS_LOG_WARN("ISS: requisição malformada do EES. Descartada.");
            continue;
        }

        NS_LOG_INFO("ISS: req=" << request.request_id << " recebida do EES.");
        start_cycle(request.request_id, from);
    }
}

void IntegratedSurveillanceSystem::start_cycle(int ees_request_id, const Address& ees_address){
    if(BreakerDeployment::NONE == m_breaker_deployment){     // Cenário sem CB.
        start_direct_cycle(ees_request_id, ees_address);

    } else if (BreakerDeployment::CALLER_NODE == m_breaker_deployment){
        m_circuit_breaker->call(ees_request_id, [this, ees_request_id, ees_address](const CameraSetReply& reply) {
            
            std::string location = simulate_location(reply.replies);
            proto::LocationResult computed_result {reply.request_id, reply.success, reply.degraded, location};

            send_reply(ees_address, computed_result);
        });
    } else {                                                 // CB no gateway: hop adicional.
        start_gateway_cycle(ees_request_id, ees_address);
    }
}

void IntegratedSurveillanceSystem::start_direct_cycle(int ees_request_id, const Address& ees_address){
    const int qtd_cameras = m_camera_caller->target_count();    // Quantas respostas o ciclo espera.
    const int cycle_id = ++m_next_cycle_id;                     // Id interno, chave de m_cycles.

    // Instancia um ciclo de chamadas direta as camêras
    DirectCycle cycle;
    cycle.ees_request_id = ees_request_id;
    cycle.ees_address = ees_address;
    cycle.replies.assign(qtd_cameras, proto::CameraReply());
    cycle.outstanding = qtd_cameras;
    m_cycles[cycle_id] = std::move(cycle);

    for (int camera_index = 0; camera_index < qtd_cameras; ++camera_index){
        if (m_cycles.find(cycle_id) == m_cycles.end()){
            break; // Uma câmera já falhou: não consulta as seguintes.
        }

        const int call_id = m_camera_caller->call(camera_index, [this, cycle_id, camera_index](bool timed_out, const proto::CameraReply& reply){
            on_camera_result(cycle_id, camera_index, timed_out, reply);
        });

        auto it = m_cycles.find(cycle_id); // Checa novamente, o ciclo pode ter terminado na chamada.
        if (it != m_cycles.end()) it->second.in_flight.push_back(call_id);
    }
}

void IntegratedSurveillanceSystem::on_camera_result(int cycle_id, int camera_index, bool timed_out, const proto::CameraReply& reply){
    auto it = m_cycles.find(cycle_id); // Nulo se o ciclo já terminou.
    if (it == m_cycles.end()) return;

    DirectCycle& cycle = it->second;
    const Address ees_address = cycle.ees_address;

    if (timed_out || !reply.success){
        // Ciclo concluído, cancela requests em voo
        for (int call_id : cycle.in_flight) m_camera_caller->cancel(call_id);

        // Sem CB não há fallback, propaga a falha ao EES.
        proto::LocationResult computed_result {cycle.ees_request_id, false, false, ""};

        m_cycles.erase(it);
        return send_reply(ees_address, computed_result);
    }

    cycle.replies[camera_index] = reply;
    cycle.outstanding = cycle.outstanding - 1;

    // Não tendo mais requisição pendente no ciclo, encerra, computa o resultados e envia de volta ao ees
    if (cycle.outstanding == 0) {
        // Ciclo concluído, cancela requests em voo
        for (int call_id : cycle.in_flight) m_camera_caller->cancel(call_id);

        proto::LocationResult computed_result {cycle.ees_request_id, true, false, simulate_location(cycle.replies)};
        
        m_cycles.erase(it);
        send_reply(ees_address, computed_result);
    }
}

void IntegratedSurveillanceSystem::start_gateway_cycle(int ees_request_id, const Address& ees_address){
    // Endereço e porta vêm do componente do gateway; o ciclo de câmeras é todo executado por ele.
    const Ipv4Address gateway_address = m_cb_gateway->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal();

    // O id do EES é reaproveitado no gateway: é único e correlaciona a volta.
    m_gateway_socket->SendTo(proto::to_packet(proto::Request(ees_request_id).serialize()), 0, InetSocketAddress(gateway_address, CircuitBreakerGateway::GATEWAY_SERVER_PORT));

    PendingGatewayCall pending;
    pending.ees_address = ees_address;
    pending.timeout = Simulator::Schedule(m_gateway_timeout, &IntegratedSurveillanceSystem::on_gateway_timeout, this, ees_request_id);
    m_gateway_calls[ees_request_id] = pending;
}

void IntegratedSurveillanceSystem::handle_gateway_response(Ptr<Socket> socket){
    Ptr<Packet> packet; // Datagrama recebido do gateway.
    Address from;

    while ((packet = socket->RecvFrom(from))){
        CameraSetReply reply;
        if (!CameraSetReply::parse(proto::from_packet(packet), reply)){
            NS_LOG_WARN("ISS: resposta malformada do gateway. Descartada.");
            continue;
        }

        auto it = m_gateway_calls.find(reply.request_id); // Nulo se o prazo já expirou.
        if (it == m_gateway_calls.end()) continue;

        Simulator::Cancel(it->second.timeout);
        const Address ees_address = it->second.ees_address;
        m_gateway_calls.erase(it);

        std::string location = simulate_location(reply.replies);
        proto::LocationResult computed_result {reply.request_id, reply.success, reply.degraded, location};

        send_reply(ees_address, computed_result);
    }
}

void IntegratedSurveillanceSystem::on_gateway_timeout(int ees_request_id){
    auto it = m_gateway_calls.find(ees_request_id); // Nulo se a resposta chegou antes do prazo.
    if (it == m_gateway_calls.end()) return;

    const Address ees_address = it->second.ees_address;
    m_gateway_calls.erase(it);

    NS_LOG_INFO("ISS: req=" << ees_request_id << " sem resposta do gateway (timeout).");

    proto::LocationResult computed_result {ees_request_id, false, false, ""};
    send_reply(ees_address, computed_result);
}

void IntegratedSurveillanceSystem::send_reply(const Address& ees_address, const proto::LocationResult& reply){
    m_server_socket->SendTo(proto::to_packet(reply.serialize()), 0, ees_address);
}

Ptr<Node> IntegratedSurveillanceSystem::get_node() const {
    return m_node;
}

} // namespace ns3