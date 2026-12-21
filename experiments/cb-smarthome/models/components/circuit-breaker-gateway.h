#ifndef CIRCUIT_BREAKER_GATEWAY_H
#define CIRCUIT_BREAKER_GATEWAY_H

#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"

#include "../circuit-breaker/circuit-breaker.h"
#include "../camera-call-service.h"

namespace ns3 {

/* 
Hop intermediário entre o ISS e as câmeras. Recebe a requisição do ISS,
executa o ciclo de câmeras através do CB e devolve o resultado do ciclo.
*/
class CircuitBreakerGateway : public SimpleRefCount<CircuitBreakerGateway> {
  private:
    Ptr<Node> m_node;                         // Nó do ns-3 onde o gateway executa.
    Ptr<Socket> m_server_socket;              // Socket UDP que atende o ISS.
    Ptr<CircuitBreaker> m_circuit_breaker;    // CB que intercepta as chamadas às câmeras.

    void handle_request(Ptr<Socket> socket);  // Callback: requisição recebida do ISS.

  public:
    static const int GATEWAY_SERVER_PORT = 9200;

    CircuitBreakerGateway(
      Ptr<Node> node,
      Ptr<CircuitBreaker> circuit_breaker
    );

    void start();

    void stop();

    Ptr<Node> get_node() const;
};

} // namespace ns3

#endif // CIRCUIT_BREAKER_GATEWAY_H
