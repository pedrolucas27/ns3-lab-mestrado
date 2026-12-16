#ifndef FAIL_FAST_FALLBACK_H
#define FAIL_FAST_FALLBACK_H

#include "fallback-strategy.h"

namespace ns3 {
    
// Falha rápida - Não mascara nada, a falha é devolvida imediatamente.
class FailFastFallback : public FallbackStrategy {
public:
    void on_success(const std::string&, const proto::CameraReply&) override {}
    bool execute(const FallbackContext&, proto::CameraReply&) override {
        return false;
    }
};

} // namespace ns3

#endif // FAIL_FAST_FALLBACK_H