#ifndef MASKING_FALLBACK_H
#define MASKING_FALLBACK_H

#include "fallback-strategy.h"

#include <map>

namespace ns3 {
    
// Mascaramento - Devolve a última resposta válida daquela câmera no lugar da que falhou.
class MaskingFallback : public FallbackStrategy {
public:
    void on_success(const std::string& camera_id, const proto::CameraReply& reply) override {
        m_last_valid[camera_id] = reply;
    }

    bool execute(const FallbackContext& context, proto::CameraReply& out) override {
        auto it = m_last_valid.find(context.camera_id);
        if (it == m_last_valid.end()) return false;    // Caso não haja uma resposta válida, propaga a falha.

        out = it->second;
        out.request_id = context.request_id;
        return true;
    }

private:
    std::map<std::string, proto::CameraReply> m_last_valid;
};

} // namespace ns3

#endif // MASKING_FALLBACK_H