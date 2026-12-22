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
    Ptr<Node> m_node;                                   // Nó do ns-3 onde este ISS executa.
    Ptr<Socket> m_server_socket;                        // Socket UDP que atende o EES.
    BreakerDeployment m_breaker_deployment;             // Indicador da implantação do CB.

    Ptr<CameraCallService> m_camera_caller;             // [Cenário sem CB] Serviço que consulta as câmeras diretamente.
    Ptr<CircuitBreaker> m_circuit_breaker;              // [Cenário CB no ISS] CB que atua no ISS.
    Ptr<CircuitBreakerGateway> m_cb_gateway;            // [Cenário CB no gateway] Componente de gateway acionado pelo ISS.

    Ptr<Socket> m_gateway_socket;                       // Socket UDP usado para falar com o gateway.
    Time m_gateway_timeout;                             // Prazo máximo de resposta do gateway.
    std::map<int, PendingGatewayCall> m_gateway_calls;  // Requisições no gateway, por ees_request_id.

    // Recebe a requisição do EES e pede as imagens às câmeras.
    void handle_ees_request(Ptr<Socket> socket);

    // Pede as imagens pelo caminho da implantação: direto, pelo CB local ou pelo gateway.
    void request_images(int ees_request_id, const Address& ees_address);

    // [Cenário sem CB] Pede a imagem de todas as câmeras e entrega o conjunto em on_reply.
    void request_images_directly(int ees_request_id, ImagesCallback on_reply);

    // [Cenário CB no gateway] Encaminha o pedido ao gateway e agenda o prazo da resposta.
    void request_images_gateway(int ees_request_id, const Address& ees_address);
    
    // Recebe o resultado do gateway e responde ao EES.
    void handle_gateway_response(Ptr<Socket> socket);
    
    // O gateway não respondeu no prazo: responde falha ao EES.
    void on_gateway_timeout(int ees_request_id);

    // Computa a localização a partir das respostas das câmeras e responde ao EES.
    void reply_to_ees(const Address& ees_address, const CameraSetReply& result);

  public:
    static const int ISS_SERVER_PORT = 9100;

    IntegratedSurveillanceSystem(
        Ptr<Node> node,
        BreakerDeployment breaker_deployment
    );

    void set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker);

    void set_camera_caller(Ptr<CameraCallService> camera_caller);

    void set_gateway(Ptr<CircuitBreakerGateway> cb_gateway, Time timeout);

    void start();

    void stop();

    Ptr<Node> get_node() const;
};

} // namespace ns3

#endif // INTEGRATED_SURVEILLANCE_SYSTEM_H