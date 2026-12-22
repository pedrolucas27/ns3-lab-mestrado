#ifndef CIRCUIT_BREAKER_H
#define CIRCUIT_BREAKER_H

#include "ns3/simple-ref-count.h"

#include "circuit-policy.h"
#include "fallback-strategy.h"
#include "../types.h"
#include "../camera-call-service.h"

#include <vector>

namespace ns3{

// Orquestra as requisições as câmeras, define a política de execução e o fallback.
class CircuitBreaker : public SimpleRefCount<CircuitBreaker> {
    private:
        Ptr<CameraCallService> m_camera_caller;                     // Serviço responsável por encaminhar as requisições às câmeras.
        
        CircuitPolicy m_policy;                                     // Máquina de estados do circuito.
        Ptr<FallbackStrategy> m_fallback;                           // Estratégia de fallback aplicada quando o circuito está aberto.
        
        // Trata o resultado de uma câmera.
        void on_camera_result(PendingImageRequest& pending, int camera_index, bool failed, const proto::CameraReply& reply);

        // Executa o fallback para cada câmera.
        std::vector<proto::CameraReply> execute_fallback(int request_id);

        // Código da resposta do fallback.
        static ResponseCode fallback_code(const std::vector<proto::CameraReply>& replies);

    public:
        CircuitBreaker(
            const CircuitPolicy& policy,
            Ptr<FallbackStrategy> fallback
        );

        void start(); // Inicia o transporte.

        void stop();  // Encerra o transporte e descarta as chamadas em aberto.

        // Pede a imagem de todas as câmeras, se o circuito permitir, e entrega o conjunto em on_reply.
        void request_images(int request_id, ImagesCallback on_reply);

        CircuitBreakerState get_state() const;

        void set_camera_caller(Ptr<CameraCallService> camera_caller);

  
};

} // namespace ns3

#endif // CIRCUIT_BREAKER_H