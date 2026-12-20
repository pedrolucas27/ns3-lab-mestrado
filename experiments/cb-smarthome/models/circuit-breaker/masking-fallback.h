#ifndef MASKING_FALLBACK_H
#define MASKING_FALLBACK_H

#include "fallback-strategy.h"

#include <map>

namespace ns3 {

// Mascaramento: devolve a última resposta válida da câmera (falha se não houver).
class MaskingFallback : public FallbackStrategy {
    private:
        std::map<std::string, proto::CameraReply> m_last_valid;
        
    public:
        void on_success(const std::string& camera_id, const proto::CameraReply& reply) override {
            m_last_valid[camera_id] = reply;
        }

        proto::CameraReply execute(const std::string& camera_id, int request_id) override {
            proto::CameraReply reply;
            auto it = m_last_valid.find(camera_id);     // Busca reply no cache associado ao camera_id
            if (it != m_last_valid.end()) {             // Se existir, recupera a última resposta válida.
                reply = it->second;
            }
            reply.request_id = request_id;
            return reply;
        }

};

} // namespace ns3

#endif // MASKING_FALLBACK_H
