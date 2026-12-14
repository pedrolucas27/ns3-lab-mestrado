#ifndef CAMERA_SYSTEM_H
#define CAMERA_SYSTEM_H

#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simple-ref-count.h"
#include "ns3/nstime.h"
#include "ns3/event-id.h"
#include "energy-buffer.h"
#include "ns3/socket.h"

#include <vector>
#include <string>

namespace ns3 {

// Estrutura que representa os metadados de uma imagem capturada pela câmera, incluindo o ID da imagem e o timestamp da captura.
struct MetadataImage {
    std::string image_id;
    double      timestamp;

    MetadataImage() : timestamp(-1.0) {}
};

// Estrutura que representa a resposta de uma requisição de imagem realizada pelo ISS.
struct CameraResponse {
    bool        success;
    std::string image_id;
    double      timestamp;

    CameraResponse() : success(false), timestamp(-1.0) {}
};

// Classe que representa o sistema de câmera, incluindo a captura de imagens, armazenamento local, transmissao via socket UDP e gerenciamento de energia.
class CameraSystem : public SimpleRefCount<CameraSystem> {
private:
    Ptr<Socket> m_socket;                             // Socket UDP que atende as chamadas do ISS.

    std::string m_camera_id;                          // Identificador único da câmera.
    std::string m_location;                           // Localizacao da câmera (ex: "sala", "cozinha")

    Ptr<Node> m_node;                                 // Nó associado da câmera em rede
    Ptr<EnergyBuffer> m_energy_buffer;                // Buffer de energia associado a câmera
    std::vector<MetadataImage> m_image_storage;       // Armazenamento local

    double m_energy_per_capture;                      // Energia consumida por captura de imagem
    double m_energy_per_transmission;                 // Energia consumida por transmissao de imagem
    double m_min_energy_threshold;                    // Carga minima para responder a requisições externas

    double m_harvest_value;                           // Valor de energia colhida
    double m_harvest_interval;                        // Intervalo de colheita de energia
    double m_recording_interval;                      // Intervalo da gravação local autonoma

    EventId m_recording_event;                        // Evento agendado de gravação local
    EventId m_harvest_event;                          // Evento agendado de colheita de energia

    void record_image();                              // Rotina que grava uma imagem localmente

    void harvest_energy();                            // Rotina que simula a colheita de energia

    void handle_request(Ptr<Socket> socket);          // Callback: responde a requisição recebida

    CameraResponse process_request();                 // Processa a request e retorna o resultado da captura

public:
    static const int CAMERA_SERVER_PORT = 9000;

    CameraSystem(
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
    );

    void start();                       // Inicializa o sistema de câmera (socket + eventos)

    void stop();                        // Cancela eventos e fecha o socket

    std::string get_camera_id();        // Retorna o ID da câmera

    std::string get_location();         // Retorna a localizacao da câmera

    Ptr<Node> get_node();               // Retorna o nó associado a câmera
};

} // namespace ns3

#endif // CAMERA_SYSTEM_H