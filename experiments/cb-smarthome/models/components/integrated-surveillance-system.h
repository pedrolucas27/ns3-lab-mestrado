#ifndef INTEGRATED_SURVEILLANCE_SYSTEM_H
#define INTEGRATED_SURVEILLANCE_SYSTEM_H

#include "ns3/address.h"
#include "ns3/event-id.h"
#include "ns3/ipv4-address.h"
#include "ns3/nstime.h"
#include "ns3/node.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"

#include "../circuit-breaker/circuit-breaker.h"
#include "../types.h"
#include "../camera-call-service.h"
#include "circuit-breaker-gateway.h"

#include <map>
#include <vector>

namespace ns3{

// Atende o EES, consulta as câmeras (via cb ou direto) e funde as respostas numa localização.
class IntegratedSurveillanceSystem : public SimpleRefCount<IntegratedSurveillanceSystem>{
  private:
    using CycleIterator = std::map<int, DirectCycle>::iterator;

    Ptr<Node> m_node;                                   // Nó do ns-3 onde este ISS executa.
    BreakerDeployment m_breaker_deployment;             // Indicador da implantação do CB.
    Ptr<Socket> m_server_socket;                        // Socket UDP que atende o EES.

    Ptr<RemoteCallService> m_camera_caller;             // [Cenário sem CB] Serviço que consulta as câmeras diretamente.
    Ptr<CircuitBreaker> m_circuit_breaker;              // [Cenário CB no ISS] CB que atua no ISS.
    Ptr<CircuitBreakerGateway> m_cb_gateway;            // [Cenário CB no gateway] Componente de gateway acionado pelo ISS.

    int m_next_cycle_id;                                // Gerador do id de ciclo do caminho direto.
    std::map<int, DirectCycle> m_cycles;                // Ciclos diretos em andamento, por cycle_id.

    Ptr<Socket> m_gateway_socket;                       // Socket UDP usado para falar com o gateway.
    Time m_gateway_timeout;                             // Prazo máximo de resposta do gateway.
    std::map<int, PendingGatewayCall> m_gateway_calls;  // Requisições no gateway, por ees_request_id.

    void handle_request(Ptr<Socket> socket);
    void start_cycle(int ees_request_id, const Address& ees_address);

    void start_direct_cycle(int ees_request_id, const Address& ees_address);
    void on_camera_result(int cycle_id, int camera_index, bool timed_out, const proto::CameraReply& reply);

    void start_gateway_cycle(int ees_request_id, const Address& ees_address);
    void handle_gateway_response(Ptr<Socket> socket);
    void on_gateway_timeout(int ees_request_id);

    void send_reply(const Address& ees_address, const proto::LocationResult& reply);

  public:
    static const int ISS_SERVER_PORT = 9100;

    IntegratedSurveillanceSystem(
        Ptr<Node> node,
        BreakerDeployment breaker_deployment
    );

    void set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker);

    void set_camera_caller(Ptr<RemoteCallService> camera_caller);

    void set_gateway(Ptr<CircuitBreakerGateway> cb_gateway, Time timeout);

    void start();

    void stop();

    Ptr<Node> get_node() const;
};

} // namespace ns3

#endif // INTEGRATED_SURVEILLANCE_SYSTEM_H