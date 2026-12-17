#ifndef CIRCUIT_BREAKER_GATEWAY_H
#define CIRCUIT_BREAKER_GATEWAY_H

#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"
#include "ns3/address.h"
#include "ns3/ipv4-address.h"
#include "ns3/event-id.h"

#include "camera-system.h"
#include "circuit-breaker.h"
#include "protocol.h"
#include "../simulation/simulation-metrics.h"

#include <map>
#include <vector>

namespace ns3 {

// Pedido do ISS repassado a uma câmera e ainda sem resposta.
struct Forward {
  int         camera;          // Índice da câmera.
  int         iss_request_id;  // Id usado pelo ISS, ecoado na resposta.
  Address     iss_address;     // Para onde responder.
  Ptr<Socket> server_socket;   // Socket (porta) por onde o ISS chamou.
  EventId     timeout;         // Expira a espera pela câmera.
};

// Nó adicional como ponte entre o ISS e CS onde CB executa.
class CircuitBreakerGateway : public SimpleRefCount<CircuitBreakerGateway> {
  private:
    Ptr<Node> m_node;                                     // Nó referência do gateway na rede.
    std::vector<Ptr<CameraSystem>> m_camera_systems;      // Conjunto de câmeras (CS) que podem ser consultadas.
    Ptr<CircuitBreaker> m_circuit_breaker;                // Circuit-Breaker associado ao nó.
    std::vector<Ipv4Address> m_camera_addresses;          // Endereço de cada câmera, na ordem de m_camera_systems.
    std::vector<Ptr<Socket>> m_server_sockets;            // Sockets que atendem o ISS, um por câmera (porta base + índice).
    Ptr<Socket> m_client_socket;                          // Socket que consulta as câmeras.
    
    double m_camera_timeout;                              // Espera máxima pela resposta da câmera (s).
    
    int m_next_forward_id;                                // Gerador do id de cada pedido repassado a câmera.
    
    Ptr<SimulationMetrics> m_metrics;                     // Coletor de métricas (opcional).
    
    std::map<int, Forward> m_forwards;                    // Pedidos repassados aguardando resposta (forward_id -> pedido).

    void handle_request(Ptr<Socket> socket);                        // Callback: recebe o pedido do ISS e repassa a câmera.
    
    void handle_response(Ptr<Socket> socket);                       // Callback: recebe a resposta da câmera e devolve ao ISS.
    
    void on_timeout(int forward_id);                                // A câmera não respondeu a tempo.
    
    void fail(const Forward& forward, FailureCause cause);          // Aplica o fallback ou devolve a falha ao ISS.
    
    void reply(const Forward& forward, proto::CameraReply reply);   // Envia a resposta ao ISS.

  public:
    static const int GATEWAY_BASE_PORT = 9100;            

    CircuitBreakerGateway(
        Ptr<Node> node,                                   
        std::vector<Ptr<CameraSystem>>& camera_systems,   
        Ptr<CircuitBreaker> circuit_breaker,              
        double camera_timeout                             
    );

    void start();                                         // Cria e liga os sockets e resolve os endereços das câmeras.

    void set_metrics(Ptr<SimulationMetrics> metrics) { m_metrics = metrics; }   // Liga o coletor de métricas

    void stop();                                          // Cancela os timeouts pendentes e fecha os sockets.
};

} // namespace ns3

#endif // CIRCUIT_BREAKER_GATEWAY_H
