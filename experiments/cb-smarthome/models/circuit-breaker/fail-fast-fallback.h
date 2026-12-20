#ifndef FAIL_FAST_FALLBACK_H
#define FAIL_FAST_FALLBACK_H

#include "fallback-strategy.h"

namespace ns3 {

// Falha rápida: devolve imediatamente uma resposta com success = false.
class FailFastFallback : public FallbackStrategy {
public:
    void on_success(const std::string&, const proto::CameraReply&) override {}

    proto::CameraReply execute(const std::string&, int request_id) override {
        proto::CameraReply reply;
        reply.request_id = request_id;
        reply.success = false;
        return reply;
    }
};

} // namespace ns3

#endif // FAIL_FAST_FALLBACK_H
