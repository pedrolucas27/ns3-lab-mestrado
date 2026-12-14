#ifndef FALLBACK_STRATEGY_H
#define FALLBACK_STRATEGY_H

// Plano de fallback do Circuit Breaker.

#include "ns3/simple-ref-count.h"
#include "ns3/ptr.h"
#include "protocol.h"

#include <string>

namespace ns3 {

// Por que a chamada não pôde ser atendida.
enum class FailureCause {
    REFUSED,        // A câmera respondeu, mas negou (sem imagem ou sem carga)
    TIMEOUT,        // A câmera não respondeu dentro do prazo
    OPEN_CIRCUIT    // O CB nem chegou a chamar: circuito aberto
};

// Tudo o que a estratégia precisa saber para decidir.
struct FallbackContext {
    std::string  camera_id;                 // Câmera que falhou
    FailureCause cause;                     // Motivo da falha
    int          request_id;                // Pedido que falhou, para ecoar na resposta
};

class FallbackStrategy : public SimpleRefCount<FallbackStrategy> {
public:
    virtual ~FallbackStrategy() = default;

    // Toda resposta boa passa por aqui, para a estratégia guardar o que precisar.
    virtual void on_success(const std::string& camera_id, const proto::CameraReply& reply) = 0;

    // true  -> 'out' preenchido, use no lugar da que falhou
    // false -> sem resposta, propague a falha
    virtual bool execute(const FallbackContext& context, proto::CameraReply& out) = 0;
};

} // namespace ns3

#endif // FALLBACK_STRATEGY_H