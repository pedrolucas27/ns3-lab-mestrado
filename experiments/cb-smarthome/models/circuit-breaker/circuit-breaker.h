#ifndef CIRCUIT_BREAKER_H
#define CIRCUIT_BREAKER_H

#include "ns3/simple-ref-count.h"

#include "circuit-policy.h"
#include "fallback-strategy.h"
#include "../types.h"
#include "../camera-call-service.h"

#include <cstddef>
#include <functional>
#include <map>
#include <vector>

namespace ns3{

/* Orquestra as requisições as câmeras, define a política de execução e o fallback, 
e reúne os resultados do ciclo das câmeras para o ISS.*/
class CircuitBreaker : public SimpleRefCount<CircuitBreaker> {
    private:
        using CycleIterator = std::map<int, PendingCycle>::iterator;

        
        Ptr<CameraCallService> m_camera_caller;                                   // Serviço responsável por encaminhar as requisições às câmeras.
        
        CircuitPolicy m_policy;                                             // Máquina de estados do circuito.
        Ptr<FallbackStrategy> m_fallback;                                   // Fallback e cache do último valor válido.
        
        int m_next_cycle_id;                                                // Gerador do id interno de ciclo.
        std::map<int, PendingCycle> m_cycles;                               // Ciclos em andamento, indexados por cycle_id.
        
        void dispatch_camera(int cycle_id, int camera_index);
        void on_call_result(int cycle_id, int camera_index, bool timed_out, const proto::CameraReply& reply);
        void resolve_camera(CycleIterator it, int camera_index, const proto::CameraReply& reply);

        void complete_cycle(CycleIterator it);                              // Todas as câmeras responderam: conjunto fresco.
        void fallback_cycle(CycleIterator it);                              // Uma falhou: o fallback responde pelo ciclo inteiro.
        void finish_cycle(CycleIterator it, const CameraSetReply& result);
        
        void abort_cycle(CycleIterator it);
    public:
        CircuitBreaker(
            const CircuitPolicy& policy,
            Ptr<FallbackStrategy> fallback
        );

        void start(); // Inicia o transporte.

        void stop();  // Encerra o transporte e descarta os ciclos em aberto.

        // Consulta todas as câmeras em nome do ISS e entrega o conjunto reunido.
        void call(int request_id, CycleCallback on_reply);

        CircuitBreakerState get_state() const;

        void set_camera_caller(Ptr<CameraCallService> camera_caller);

  
};

} // namespace ns3

#endif // CIRCUIT_BREAKER_H