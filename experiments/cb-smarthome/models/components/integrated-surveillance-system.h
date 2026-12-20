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
#include "../protocol.h"
#include "../remote-call-service.h"

#include <map>
#include <vector>

namespace ns3{

// Onde o Circuit Breaker está implantado
enum class BreakerDeployment {
    NONE,        
    CALLER_NODE, 
    GATEWAY_NODE
};

// Atende o EES, consulta as câmeras (via cb ou direto) e funde as respostas numa localização.
class IntegratedSurveillanceSystem : public SimpleRefCount<IntegratedSurveillanceSystem>{
  private:
    // Ciclo do caminho direto, sem CB: uma requisição do EES e as chamadas que ela gerou.
    struct DirectCycle{
        int ees_request_id;                       // Id do pedido do EES, devolvido na resposta.
        Address ees_address;                      // Remetente, para onde a resposta volta.
        std::vector<proto::CameraReply> replies;  // Resposta de cada câmera, por índice.
        int outstanding;                          // Câmeras que ainda não responderam.
        std::vector<int> in_flight;               // Chamadas em voo, canceladas se o ciclo terminar antes.
    };

    using CycleIterator = std::map<int, DirectCycle>::iterator;

    // Requisição encaminhada ao gateway, aguardando o resultado do ciclo.
    struct PendingGatewayCall{
        Address ees_address;                      // Remetente, para onde a resposta volta.
        EventId timeout;                          // Prazo de resposta do gateway.
    };

    Ptr<Node> m_node;                               // Nó do ns-3 onde este ISS executa.
    Ptr<Socket> m_server_socket;                    // Socket UDP que atende o EES.
    BreakerDeployment m_breaker_deployment;         // Indicador da implantação do CB.

    Ptr<RemoteCallService> m_camera_caller;         // Serviço que consulta as câmeras.
    Ptr<CircuitBreaker> m_circuit_breaker;          // Opcional: nulo no cenário sem CB.

    int m_next_cycle_id;                            // Gerador do id de ciclo do caminho direto.
    std::map<int, DirectCycle> m_cycles;            // Ciclos diretos em andamento, por cycle_id.

    Ptr<Node> m_gateway_node;                       // Nó do gateway (implantação GATEWAY_NODE).
    Ipv4Address m_gateway_address;                  // Endereço do gateway, resolvido em start().
    Ptr<Socket> m_gateway_socket;                   // Socket UDP usado para falar com o gateway.
    Time m_gateway_timeout;                         // Prazo máximo de resposta do gateway.
    std::map<int, PendingGatewayCall> m_gateway_calls; // Requisições no gateway, por ees_request_id.

    void handle_request(Ptr<Socket> socket);
    void start_cycle(int ees_request_id, const Address& ees_address);

    void start_direct_cycle(int ees_request_id, const Address& ees_address);
    void on_camera_result(int cycle_id, int camera_index, bool timed_out, const proto::CameraReply& reply);
    void finish_direct_cycle(CycleIterator it, bool success);

    void start_gateway_cycle(int ees_request_id, const Address& ees_address);
    void handle_gateway_response(Ptr<Socket> socket);
    void on_gateway_timeout(int ees_request_id);

    // Funde o resultado de um ciclo com CB (local ou no gateway) e responde ao EES.
    void reply_cycle_result(int ees_request_id, const Address& ees_address, bool success, bool degraded,
                            const std::vector<std::string>& locations);

    void send_reply(const Address& ees_address, const proto::LocationResult& reply);

    // Índice da câmera que relatou presença.
    int locate() const;

  public:
    static const int ISS_SERVER_PORT = 9100;

    IntegratedSurveillanceSystem(
        Ptr<Node> node,
        BreakerDeployment breaker_deployment
    );

    void set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker);

    void set_camera_caller(Ptr<RemoteCallService> camera_caller);

    // Implantação GATEWAY_NODE: nó do gateway e prazo de espera pela resposta dele.
    void set_gateway(Ptr<Node> gateway_node, Time timeout);

    void start();

    void stop();

    Ptr<Node> get_node() const;
};

} // namespace ns3

#endif // INTEGRATED_SURVEILLANCE_SYSTEM_H