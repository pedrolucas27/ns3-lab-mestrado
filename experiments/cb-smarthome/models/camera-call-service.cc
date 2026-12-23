#include "camera-call-service.h"

#include "ns3/assert.h"
#include "ns3/inet-socket-address.h"
#include "ns3/ipv4.h"
#include "ns3/log.h"
#include "ns3/simulator.h"
#include "ns3/udp-socket-factory.h"

#include <utility>

namespace ns3{

NS_LOG_COMPONENT_DEFINE("CameraCallService");

CameraCallService::CameraCallService(Ptr<Node> node,
                                     const std::vector<Ptr<CameraSystem>>& targets,
                                     Time timeout)
    : m_node(node),
      m_targets(targets),
      m_timeout(timeout),
      m_next_call_id(0)
{}

void CameraCallService::start(){
    m_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_socket->Bind();
    m_socket->SetRecvCallback(MakeCallback(&CameraCallService::handle_response, this));

    m_addresses.clear();
    for (const auto& target : m_targets){
        m_addresses.push_back(target->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal());
    }
}

void CameraCallService::stop(){
    for (auto& entry : m_calls){
        Simulator::Cancel(entry.second.timeout);
    }
    m_calls.clear();

    if (m_socket){
        m_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_socket->Close();
    }
}

void CameraCallService::request_image(int target_index, CallResultCallback on_result){
    const int call_id = ++m_next_call_id; // Correlaciona este pedido com a resposta.

    m_socket->SendTo(proto::to_packet(proto::Request(call_id).serialize()), 0,
                     InetSocketAddress(m_addresses[target_index], CameraSystem::CAMERA_SERVER_PORT));

    PendingCall pending;
    pending.on_result = std::move(on_result);
    pending.timeout = Simulator::Schedule(m_timeout, &CameraCallService::on_timeout, this, call_id);
    m_calls[call_id] = std::move(pending);
}

void CameraCallService::handle_response(Ptr<Socket> socket){
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))){
        proto::CameraReply reply;
        if (!proto::CameraReply::parse(proto::from_packet(packet), reply)){
            continue;
        }

        auto it = m_calls.find(reply.request_id); // Chamada correspondente.
        if (it == m_calls.end()){
            continue; // Resposta após o prazo: a chamada já foi contabilizada como falha.
        }

        // Resposta correspondente chegou, aplica callback de resultado
        CallResultCallback on_result = std::move(it->second.on_result);
        Simulator::Cancel(it->second.timeout);
        m_calls.erase(it);

        on_result(false, reply);
    }
}

void CameraCallService::on_timeout(int call_id){
    auto it = m_calls.find(call_id);
    NS_ASSERT(it != m_calls.end()); // A resposta cancela este evento antes de remover a chamada.

    CallResultCallback on_result = std::move(it->second.on_result);
    m_calls.erase(it);

    NS_LOG_INFO("CameraCallService: chamada " << call_id << " expirou.");
    on_result(true, proto::CameraReply());
}

int CameraCallService::target_count() const{
    return m_targets.size();
}

std::string CameraCallService::target_id(int target_index) const{
    return m_targets[target_index]->get_camera_id();
}

} // namespace ns3
