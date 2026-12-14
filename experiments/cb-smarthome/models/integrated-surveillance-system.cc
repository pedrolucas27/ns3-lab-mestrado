#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"
#include "ns3/core-module.h"

#include "integrated-surveillance-system.h"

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
    m_requests_sent(0)
{}

void IntegratedSurveillanceSystem::start() {
    TypeId tid = UdpSocketFactory::GetTypeId();

    m_server_socket = Socket::CreateSocket(m_node, tid);
    m_server_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), ISS_SERVER_PORT));
    m_server_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_request, this));

    m_client_socket = Socket::CreateSocket(m_node, tid);
    m_client_socket->Bind();
    m_client_socket->SetRecvCallback(MakeCallback(&IntegratedSurveillanceSystem::handle_response, this));

    for (const auto& cs : m_camera_systems) {
        m_camera_addresses.push_back(cs->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal());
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

// Requisição do EES - abre uma request pedding e consulta a primeira câmera.
void IntegratedSurveillanceSystem::handle_request(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::Request request;
        if (!proto::Request::parse(proto::from_packet(packet), request)) {
            NS_LOG_WARN("ISS: requisição malformada do EES. Descartada.");
            continue;
        }

        // Cria um atendimento advindo do EES - consulta as câmeras.
        PendingRequest& pending = m_pending[request.request_id];
        pending.ees_address = from;
        pending.next_camera = 0;

        // Inicia a consulta nas câmeras pela de índice 0
        query_next_camera(request.request_id);
    }
}

// Consulta as câmeras. Se acabaram, computa e responde ao EES.
void IntegratedSurveillanceSystem::query_next_camera(int ees_request_id) {
    
    // Checa se existe uma request pendente do EES com o id informado. Caso não, encerra.
    auto it = m_pending.find(ees_request_id);
    if (it == m_pending.end()) return;
    
    // Consultou todas as câmeras? Então computa o resultado e responde ao EES.
    PendingRequest& pending = it->second;
    if (pending.next_camera >= m_camera_addresses.size()) {
        SurveillanceResult result = compute_results(pending.replies);
        finish_request(ees_request_id, result);
        return;
    }

    // Cada pedido a câmera ganha um id próprio, para casar com a resposta.
    int camera_request_id = ++m_requests_sent;
    m_camera_to_request[camera_request_id] = ees_request_id;

    proto::Request request(camera_request_id);

    Ipv4Address addr = m_camera_addresses[pending.next_camera];
    m_client_socket->SendTo(proto::to_packet(request.serialize()), 0, InetSocketAddress(addr, CameraSystem::CAMERA_SERVER_PORT));

    NS_LOG_INFO("ISS: req=" << ees_request_id << " -> " << m_camera_systems[pending.next_camera]->get_camera_id() << " cam_req=" << camera_request_id);

    pending.timeout = Simulator::Schedule(Seconds(m_camera_timeout), &IntegratedSurveillanceSystem::on_camera_timeout, this, ees_request_id, camera_request_id);
}

// Resposta de câmera: avança a sequência ou aborta a request pendente.
void IntegratedSurveillanceSystem::handle_response(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::CameraReply reply;
        if (!proto::CameraReply::parse(proto::from_packet(packet), reply)) {
            NS_LOG_WARN("ISS: resposta de câmera malformada. Descartada.");
            continue;
        }

        auto link = m_camera_to_request.find(reply.request_id);
        if (link == m_camera_to_request.end()) {
            NS_LOG_WARN("ISS: cam_req=" << reply.request_id << " sem pendência. Descartada.");
            continue;
        }
        int ees_request_id = link->second;
        m_camera_to_request.erase(link);

        auto it = m_pending.find(ees_request_id);
        if (it == m_pending.end()) continue;
        PendingRequest& pending = it->second;

        Simulator::Cancel(pending.timeout);

        // Recusou: o atendimento inteiro falha; as seguintes não são consultadas.
        if (!reply.success) {
            NS_LOG_WARN("ISS: req=" << ees_request_id << " abortada, " << m_camera_systems[pending.next_camera]->get_camera_id() << " recusou, coletadas=" << pending.replies.size());
            finish_request(ees_request_id, SurveillanceResult());
            continue;
        }

        pending.replies.push_back(reply);
        pending.next_camera++;
        query_next_camera(ees_request_id);
    }
}

void IntegratedSurveillanceSystem::on_camera_timeout(int ees_request_id, int camera_request_id) {
    m_camera_to_request.erase(camera_request_id);

    auto it = m_pending.find(ees_request_id);
    if (it == m_pending.end()) return;

    NS_LOG_WARN("ISS: req=" << ees_request_id << " abortada, timeout de " << m_camera_systems[it->second.next_camera]->get_camera_id() << ", coletadas=" << it->second.replies.size());

    finish_request(ees_request_id, SurveillanceResult());
}

// Encerra o atendimento e responde ao EES. Único ponto de resposta.
void IntegratedSurveillanceSystem::finish_request(int ees_request_id, const SurveillanceResult& result) {
    auto it = m_pending.find(ees_request_id);
    if (it == m_pending.end()) return;

    PendingRequest pending = it->second;
    Simulator::Cancel(pending.timeout);
    m_pending.erase(it);

    proto::SurveillanceReply reply;
    reply.request_id        = ees_request_id;
    reply.success           = result.success;
    reply.location          = result.success ? result.location : std::string();
    reply.last_seen         = result.last_seen;
    reply.cameras_reporting = result.cameras_reporting;

    m_server_socket->SendTo(proto::to_packet(reply.serialize()), 0, pending.ees_address);
}

// Agrega as respostas deste atendimento. Nada sobrevive à chamada.
SurveillanceResult IntegratedSurveillanceSystem::compute_results(const std::vector<proto::CameraReply>& replies){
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

} // namespace ns3