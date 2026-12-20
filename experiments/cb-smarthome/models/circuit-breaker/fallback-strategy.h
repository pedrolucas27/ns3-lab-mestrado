#ifndef FALLBACK_STRATEGY_H
#define FALLBACK_STRATEGY_H

#include "ns3/simple-ref-count.h"
#include "../protocol.h"

#include <string>

namespace ns3 {

// Resposta aplicada pelo Circuit Breaker quando o circuito barra a chamada.
class FallbackStrategy : public SimpleRefCount<FallbackStrategy> {
public:
    virtual ~FallbackStrategy() = default;

    virtual void on_success(const std::string& camera_id, const proto::CameraReply& reply) = 0;
    virtual proto::CameraReply execute(const std::string& camera_id, int request_id) = 0;
};

} // namespace ns3

#endif // FALLBACK_STRATEGY_H
