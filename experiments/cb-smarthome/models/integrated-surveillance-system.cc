#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"
#include "ns3/core-module.h"

#include "integrated-surveillance-system.h"
#include "circuit-breaker-gateway.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("IntegratedSurveillanceSystem");

IntegratedSurveillanceSystem::IntegratedSurveillanceSystem(
    Ptr<Node> node,
    std::vector<Ptr<CameraSystem>>& camera_systems,
    double camera_timeout
):
    m_node(node),
    m_camera_systems(camera_systems),
    m_camera_timeout(camera_timeout),
    m_next_camera_request_id(0)
{}

void IntegratedSurveillanceSystem::start() {
    TypeId tid = UdpSocketFactory::GetTypeId();

    m_server_socket = Socket::CreateSocket(m_node, tid);
    m_server_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), ISS_SERVER_PORT));
    m_server_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_request, this));

    m_client_socket = Socket::CreateSocket(m_node, tid);
    m_client_socket->Bind();
    m_client_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_response, this));

    // Na ordem do vetor, não de um mapa por IP: CS#1 tem de ser a primeira.
    // Com gateway, a câmera i é chamada no gateway, porta GATEWAY_BASE_PORT + i.
    for (int i = 0; i < m_camera_systems.size(); ++i) {
        Ptr<Node> target = m_gateway ? m_gateway : m_camera_systems[i]->get_node();
        m_camera_addresses.push_back(target->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal());
        m_camera_ports.push_back(m_gateway ? CircuitBreakerGateway::GATEWAY_BASE_PORT + i : CameraSystem::CAMERA_SERVER_PORT);
    }
}

void IntegratedSurveillanceSystem::stop() {
    for (auto& entry : m_pending) Simulator::Cancel(entry.second.timeout);
    m_pending.clear();
    m_camera_to_request.clear();

    if (m_server_socket) {
        m_server_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_server_socket->Close();
    }
    if (m_client_socket) {
        m_client_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_client_socket->Close();
    }
}

// Requisição do EES - abre um atendimento e consulta a primeira câmera.
void IntegratedSurveillanceSystem::handle_request(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::Request request;
        if (!proto::Request::parse(proto::from_packet(packet), request)) {
            NS_LOG_WARN("ISS: requisição malformada do EES. Descartada.");
            continue;
        }

        PendingRequest& pending = m_pending[request.request_id];
        pending.ees_address = from;
        pending.next_camera = 0;

        query_next_camera(request.request_id);
    }
}

// Consulta a próxima câmera da sequência. Se acabaram, computa e responde ao EES.
void IntegratedSurveillanceSystem::query_next_camera(int ees_request_id) {
    auto it = m_pending.find(ees_request_id);
    if (it == m_pending.end()) return;

    PendingRequest& pending = it->second;

    // Consultou todas as câmeras? Então computa o resultado e responde ao EES.
    if (pending.next_camera >= m_camera_addresses.size()) {
        finish_request(ees_request_id, compute_results(pending.replies));
        return;
    }

    // Circuito aberto: nem chama a câmera.
    if (m_circuit_breaker && !m_circuit_breaker->allow_request()) {
        on_camera_failure(ees_request_id, FailureCause::OPEN_CIRCUIT);
        return;
    }

    // Cada pedido a câmera ganha um id próprio, para casar com a resposta.
    int camera_request_id = ++m_next_camera_request_id;
    m_camera_to_request[camera_request_id] = ees_request_id;

    proto::Request request(camera_request_id);
    m_client_socket->SendTo(proto::to_packet(request.serialize()), 0,
        InetSocketAddress(m_camera_addresses[pending.next_camera], m_camera_ports[pending.next_camera]));

    NS_LOG_INFO("ISS: req=" << ees_request_id << " -> "
                << m_camera_systems[pending.next_camera]->get_camera_id()
                << " cam_req=" << camera_request_id);

    // Transforma a falta de resposta em falha observável.
    pending.timeout = Simulator::Schedule(Seconds(m_camera_timeout),
        &IntegratedSurveillanceSystem::on_camera_timeout, this, ees_request_id, camera_request_id);
}

// Resposta de câmera: avança a sequência ou aborta o atendimento.
void IntegratedSurveillanceSystem::handle_response(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::CameraReply reply;
        if (!proto::CameraReply::parse(proto::from_packet(packet), reply)) {
            NS_LOG_WARN("ISS: resposta de câmera malformada. Descartada.");
            continue;
        }

        // Existe request pendente para este cam_req? Se não, o timeout já abortou e esta resposta chegou atrasada.
        auto link = m_camera_to_request.find(reply.request_id);
        if (link == m_camera_to_request.end()) {
            NS_LOG_WARN("ISS: cam_req=" << reply.request_id << " sem pendência. Descartada.");
            continue;
        }
        int ees_request_id = link->second;
        m_camera_to_request.erase(link);

        if (m_metrics && m_metrics->take_open_circuit_call(reply.request_id))
            m_metrics->on_open_circuit(ees_request_id);

        PendingRequest& pending = m_pending.at(ees_request_id);
        Simulator::Cancel(pending.timeout);

        // Falha explícita só vem do gateway: recupera a causa real (timeout ou circuito aberto).
        if (!reply.success) {
            bool timeout = m_metrics && m_metrics->take_timeout_call(reply.request_id);
            on_camera_failure(ees_request_id, timeout ? FailureCause::TIMEOUT : FailureCause::REFUSED);
            continue;
        }

        if (m_circuit_breaker)
            m_circuit_breaker->on_success(m_camera_systems[pending.next_camera]->get_camera_id(), reply);

        accept_reply(ees_request_id, reply);
    }
}

void IntegratedSurveillanceSystem::accept_reply(int ees_request_id, const proto::CameraReply& reply) {
    PendingRequest& pending = m_pending.at(ees_request_id);
    pending.replies.push_back(reply);
    pending.next_camera++;
    query_next_camera(ees_request_id);
}

// Falha na câmera atual: se o CB devolver uma resposta (fallback), segue; senão aborta (Listing 1 do artigo).
void IntegratedSurveillanceSystem::on_camera_failure(int ees_request_id, FailureCause cause) {
    if (m_metrics && cause == FailureCause::OPEN_CIRCUIT)
        m_metrics->on_open_circuit(ees_request_id);

    PendingRequest& pending = m_pending.at(ees_request_id);
    const std::string camera_id = m_camera_systems[pending.next_camera]->get_camera_id();

    proto::CameraReply fallback;
    if (m_circuit_breaker && m_circuit_breaker->on_failure(FallbackContext{camera_id, cause, ees_request_id}, fallback)) {
        NS_LOG_INFO("ISS: req=" << ees_request_id << " fallback para " << camera_id << ".");
        accept_reply(ees_request_id, fallback);
        return;
    }

    if (m_metrics)
        m_metrics->on_aborted(ees_request_id, cause == FailureCause::TIMEOUT);

    NS_LOG_WARN("ISS: req=" << ees_request_id << " abortada, falha em " << camera_id
                << " (causa " << static_cast<int>(cause) << "), coletadas=" << pending.replies.size());
    finish_request(ees_request_id, SurveillanceResult());
}

// A câmera não respondeu dentro de m_camera_timeout.
void IntegratedSurveillanceSystem::on_camera_timeout(int ees_request_id, int camera_request_id) {
    m_camera_to_request.erase(camera_request_id);

    on_camera_failure(ees_request_id, FailureCause::TIMEOUT);
}

// Encerra o atendimento e responde ao EES. Único ponto de resposta.
void IntegratedSurveillanceSystem::finish_request(int ees_request_id, const SurveillanceResult& result) {
    auto it = m_pending.find(ees_request_id);
    if (it == m_pending.end()) return;

    Address ees_address = it->second.ees_address;
    m_pending.erase(it);

    if (m_metrics)
        m_metrics->on_finished(ees_request_id, result.success);

    proto::SurveillanceReply reply;
    reply.request_id        = ees_request_id;
    reply.success           = result.success;
    reply.location          = result.location;
    reply.last_seen         = result.last_seen;
    reply.cameras_reporting = result.cameras_reporting;

    m_server_socket->SendTo(proto::to_packet(reply.serialize()), 0, ees_address);
}

// Agrega as respostas deste atendimento.
SurveillanceResult IntegratedSurveillanceSystem::compute_results(const std::vector<proto::CameraReply>& replies) {
    SurveillanceResult result;

    for (const auto& reply : replies) {
        result.cameras_reporting++;
        if (reply.timestamp > result.last_seen) {
            result.last_seen = reply.timestamp;
            result.location  = reply.location;
        }
    }

    result.success = (result.cameras_reporting > 0) && !result.location.empty();
    return result;
}

Ptr<Node> IntegratedSurveillanceSystem::get_node() {
    return m_node;
}

void IntegratedSurveillanceSystem::set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker){
    m_circuit_breaker = circuit_breaker;
}

void IntegratedSurveillanceSystem::set_gateway(Ptr<Node> gateway){
    m_gateway = gateway;
}

} // namespace ns3