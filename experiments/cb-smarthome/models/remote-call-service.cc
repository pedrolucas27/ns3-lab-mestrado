#include "remote-call-service.h"

#include "ns3/inet-socket-address.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"

#include <utility>

namespace ns3{

NS_LOG_COMPONENT_DEFINE("RemoteCallService");

RemoteCallService::RemoteCallService(Ptr<Node> node,
                                     const std::vector<Ptr<CameraSystem>>& targets,
                                     Time timeout)
    : m_node(node),
      m_targets(targets),
      m_timeout(timeout),
      m_next_call_id(0)
{}

void RemoteCallService::start(){
    m_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_socket->Bind();
    m_socket->SetRecvCallback(MakeCallback(&RemoteCallService::handle_response, this));

    m_addresses.clear();
    for (const auto& target : m_targets){
        m_addresses.push_back(target->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal());
    }
}

void RemoteCallService::stop(){
    for (auto& entry : m_calls){
        Simulator::Cancel(entry.second.timeout);
    }
    m_calls.clear();

    if (m_socket){
        m_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_socket->Close();
    }
}

int RemoteCallService::call(int target_index, CallResultCallback on_result){
    const int call_id = ++m_next_call_id; // Correlaciona este pedido com a resposta.

    m_socket->SendTo(proto::to_packet(proto::Request(call_id).serialize()), 0,
                     InetSocketAddress(m_addresses[target_index], CameraSystem::CAMERA_SERVER_PORT));

    PendingCall pending;
    pending.on_result = std::move(on_result);
    pending.timeout = Simulator::Schedule(m_timeout, &RemoteCallService::on_timeout, this, call_id);
    m_calls[call_id] = std::move(pending);

    return call_id;
}

void RemoteCallService::cancel(int call_id){
    auto it = m_calls.find(call_id); // Nulo se a chamada já terminou.
    if (it == m_calls.end()){
        return;
    }

    Simulator::Cancel(it->second.timeout);
    m_calls.erase(it);
}

void RemoteCallService::handle_response(Ptr<Socket> socket){
    Ptr<Packet> packet; // Datagrama recebido do alvo.
    Address from;       // Remetente, não usado: a correlação é pelo call_id.

    while ((packet = socket->RecvFrom(from))){
        proto::CameraReply reply; // Resposta desserializada.
        if (!proto::CameraReply::parse(proto::from_packet(packet), reply)){
            continue;
        }

        // Na chegada, reply.request_id carrega o call_id enviado ao alvo.
        auto it = m_calls.find(reply.request_id); // Chamada correspondente.
        if (it == m_calls.end()){
            continue; // Resposta atrasada ou cancelada: a chamada já terminou.
        }

        // Resposta correspondente chegou, aplica callback de resultado
        CallResultCallback on_result = std::move(it->second.on_result);
        Simulator::Cancel(it->second.timeout);
        m_calls.erase(it);

        on_result(false, reply);
    }
}

void RemoteCallService::on_timeout(int call_id){
    auto it = m_calls.find(call_id); // Nulo se a resposta chegou antes do prazo.
    if (it == m_calls.end()){
        return;
    }

    CallResultCallback on_result = std::move(it->second.on_result);
    m_calls.erase(it);

    NS_LOG_INFO("RemoteCallService: chamada " << call_id << " expirou.");
    on_result(true, proto::CameraReply());
}

int RemoteCallService::target_count() const{
    return m_targets.size();
}

std::string RemoteCallService::target_id(int target_index) const{
    return m_targets[target_index]->get_camera_id();
}

} // namespace ns3
