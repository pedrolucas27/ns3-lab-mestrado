#include "camera-system.h"
#include "../protocol.h"

#include "ns3/log.h"
#include "ns3/core-module.h"
#include "ns3/udp-socket-factory.h"
#include "ns3/inet-socket-address.h"

#include <algorithm>

namespace ns3 {

NS_LOG_COMPONENT_DEFINE("CameraSystem");

CameraSystem::CameraSystem(
    std::string camera_id,
    std::string location,
    Ptr<Node> node,
    Ptr<EnergyBuffer> energy_buffer,
    double energy_per_capture,
    double energy_per_transmission,
    double min_energy_threshold,
    double harvest_value,
    double harvest_interval,
    double recording_interval
):
    m_camera_id(camera_id),
    m_location(location),
    m_node(node),
    m_energy_buffer(energy_buffer),
    m_energy_per_capture(energy_per_capture),
    m_energy_per_transmission(energy_per_transmission),
    m_min_energy_threshold(min_energy_threshold),
    m_harvest_value(harvest_value),
    m_harvest_interval(harvest_interval),
    m_recording_interval(recording_interval)
{}

void CameraSystem::start() {
    m_socket = Socket::CreateSocket(m_node, UdpSocketFactory::GetTypeId());
    m_socket->Bind(InetSocketAddress(Ipv4Address::GetAny(), CAMERA_SERVER_PORT));
    m_socket->SetRecvCallback(MakeCallback(&CameraSystem::handle_request, this));

    record_image();
    harvest_energy();
}

void CameraSystem::stop() {
    Simulator::Cancel(m_recording_event);
    Simulator::Cancel(m_harvest_event);
    if (m_socket) {
        m_socket->SetRecvCallback(MakeNullCallback<void, Ptr<Socket>>());
        m_socket->Close();
    }
}

void CameraSystem::harvest_energy() {
    double headroom = m_energy_buffer->get_max_energy_amount() - m_energy_buffer->get_energy_amount();
    double harvested = std::min(m_harvest_value, std::max(0.0, headroom));

    if (harvested > 0) {
        m_energy_buffer->recharge(harvested);
        NS_LOG_INFO(m_camera_id << ": colheu " << harvested << ". Energia atual: " << m_energy_buffer->get_energy_amount() << ".");
    }
    
    m_harvest_event = Simulator::Schedule(Seconds(m_harvest_interval), &CameraSystem::harvest_energy, this);
}

void CameraSystem::record_image() {
    if (m_energy_buffer->get_energy_amount() >= m_energy_per_capture) {

        m_energy_buffer->consume_energy(m_energy_per_capture);

        MetadataImage newImage;
        newImage.image_id  = "image_" + std::to_string(m_image_storage.size() + 1);
        newImage.timestamp = Simulator::Now().GetSeconds();
        m_image_storage.push_back(newImage);

        NS_LOG_INFO(m_camera_id << ": imagem capturada " << newImage.image_id << " em " << newImage.timestamp << ".");
    } else {
        NS_LOG_WARN(m_camera_id << ": sem energia suficiente para registrar imagem.");
    }

    m_recording_event = Simulator::Schedule(Seconds(m_recording_interval), &CameraSystem::record_image, this);
}

proto::CameraReply CameraSystem::process_request(int request_id) {
    proto::CameraReply reply;
    reply.request_id = request_id;   // Para o chamador casar a resposta.

    if (m_image_storage.empty()) {
        NS_LOG_WARN(m_camera_id << ": nenhuma imagem disponivel para transmissao.");
        reply.success = false;
        return reply;
    }

    double current_energy = m_energy_buffer->get_energy_amount();
    if ((current_energy - m_energy_per_transmission) < m_min_energy_threshold) {
        reply.success = false;
        NS_LOG_WARN(m_camera_id << ": carga insuficiente para atender a solicitacao.");
        return reply;
    }

    const MetadataImage& lastImage = m_image_storage.back();

    reply.success    = true;
    reply.image_id   = lastImage.image_id;
    reply.timestamp  = lastImage.timestamp;
    reply.location   = m_location;

    m_energy_buffer->consume_energy(m_energy_per_transmission);

    NS_LOG_INFO(m_camera_id << ": imagem transmitida " << lastImage.image_id << " em " << lastImage.timestamp << ".");

    return reply;
}

void CameraSystem::handle_request(Ptr<Socket> socket) {
    Ptr<Packet> packet;
    Address from;

    while ((packet = socket->RecvFrom(from))) {
        proto::Request request;
        if (!proto::Request::parse(proto::from_packet(packet), request)) {
            NS_LOG_WARN(m_camera_id << ": requisição malformada. Descartada.");
            continue;
        }

        proto::CameraReply reply = process_request(request.request_id);

        // Sem energia ou sem imagem: omissão, a câmera não responde.
        if (reply.success)
            socket->SendTo(proto::to_packet(reply.serialize()), 0, from);
    }
}

std::string CameraSystem::get_camera_id(){ 
    return m_camera_id; 
}

std::string CameraSystem::get_location(){ 
    return m_location; 
}

Ptr<Node> CameraSystem::get_node(){ 
    return m_node; 
}

} // namespace ns3