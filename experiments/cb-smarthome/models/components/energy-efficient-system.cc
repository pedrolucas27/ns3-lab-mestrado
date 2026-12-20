#include "energy-efficient-system.h"
#include "../protocol.h"

#include "ns3/log.h"
#include "ns3/ipv4.h"
#include "ns3/core-module.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("EnergyEfficientSystem");

EnergyEfficientSystem::EnergyEfficientSystem(
    Ptr<Node> node,
    Ptr<IntegratedSurveillanceSystem> integrated_system,
    int requests_total,
    double request_interval,
    SimulationMetrics& metrics
):
    m_node(node),
    m_integrated_system(integrated_system),
    m_metrics(metrics),
    m_requests_total(requests_total),
    m_request_interval(request_interval),
    m_requests_sent(0),
    m_pending_request_id(0)
{}

void EnergyEfficientSystem::start(){
    m_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_socket->Bind();
    m_socket->SetRecvCallback(MakeCallback(&EnergyEfficientSystem::handle_response, this));

    send_request();
}

void EnergyEfficientSystem::stop() {
    Simulator::Cancel(m_send_event);

    if (m_socket) {
        m_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_socket->Close();
    }
}

void EnergyEfficientSystem::send_request() {
    if (m_requests_sent >= m_requests_total) return;

    int request_id = ++m_requests_sent;
    m_pending_request_id = request_id;

    proto::Request request(request_id);

    m_pending_sent_at = Simulator::Now();

    Ipv4Address iss_address = m_integrated_system->get_node()->GetObject<Ipv4>()->GetAddress(1, 0).GetLocal();
    m_socket->SendTo(proto::to_packet(request.serialize()), 0, InetSocketAddress(iss_address, IntegratedSurveillanceSystem::ISS_SERVER_PORT));

    m_metrics.add_request_sent();
    NS_LOG_INFO("req=" << request_id << " enviada");

    if (m_requests_sent < m_requests_total) {
        m_send_event = Simulator::Schedule(Seconds(m_request_interval), &EnergyEfficientSystem::send_request, this);
    }
}

void EnergyEfficientSystem::handle_response(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::LocationResult reply;
        if (!proto::LocationResult::parse(proto::from_packet(packet), reply)) {
            NS_LOG_WARN("Resposta malformada do ISS. Descartada.");
            continue;
        }

        if (reply.request_id != m_pending_request_id) {
            NS_LOG_WARN("Resposta fora de ordem (id " << reply.request_id << ", esperado " << m_pending_request_id << "). Descartada.");
            continue;
        }
        m_pending_request_id = 0;
        const double response_time_ms = (Simulator::Now() - m_pending_sent_at).GetSeconds() * 1000.0;

        m_metrics.add_result(reply.request_id, reply, response_time_ms);

        if (!reply.success) {
            NS_LOG_WARN("ISS respondeu sem resultado válido à requisição " << reply.request_id << ".");
            continue;   
        }

        NS_LOG_INFO("Morador em " << reply.location << " - requisição " << reply.request_id << " atendida.");
    }

    if(m_requests_sent >= m_requests_total && m_pending_request_id == 0){
        NS_LOG_INFO(m_requests_sent << " requisições concluídas.");
        
        Simulator::Stop();
    }
}

}