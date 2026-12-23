#include "circuit-breaker.h"

#include "ns3/log.h"

#include <memory>
#include <utility>

namespace ns3{

NS_LOG_COMPONENT_DEFINE("CircuitBreaker");

CircuitBreaker::CircuitBreaker(
    const CircuitPolicy& policy,
    Ptr<FallbackStrategy> fallback
)
    : m_policy(policy),
    m_fallback(fallback)
{}

void CircuitBreaker::start(){
    m_camera_caller->start();
}

void CircuitBreaker::stop(){
    m_camera_caller->stop();
}

void CircuitBreaker::request_images(int request_id, ImagesCallback on_reply){
    const int camera_count = m_camera_caller->target_count();
    auto pending = std::make_shared<PendingImageRequest>(request_id, camera_count, std::move(on_reply));

    for (int i = 0; i < camera_count; ++i){
        if (!m_policy.allow_request()){
            std::vector<proto::CameraReply> replies = execute_fallback(request_id);
            ResponseCode code = fallback_code(replies);
            return pending->finish(code, std::move(replies));
        }

        m_camera_caller->request_image(i, [this, pending, i](bool timed_out, const proto::CameraReply& reply) {
            on_camera_result(*pending, i, timed_out || !reply.success, reply);
        });
    }
}

void CircuitBreaker::on_camera_result(PendingImageRequest& pending, int camera_index, bool failed, const proto::CameraReply& reply){
    m_policy.record_result(failed ? CallOutcome::FAILURE : CallOutcome::SUCCESS);

    if (pending.finished()) return; // Pedido já respondido.

    if (!failed){
        m_fallback->on_success(m_camera_caller->target_id(camera_index), reply);
    }

    // Encerra o pedido se a câmera falhou ou se esta era a última resposta esperada.
    pending.add_result(camera_index, failed, reply);
}

std::vector<proto::CameraReply> CircuitBreaker::execute_fallback(int request_id){
    std::vector<proto::CameraReply> replies;
    for (int i = 0; i < m_camera_caller->target_count(); ++i){
        proto::CameraReply reply = m_fallback->execute(m_camera_caller->target_id(i), request_id);
        replies.push_back(reply);
    }
    return replies;
}

ResponseCode CircuitBreaker::fallback_code(const std::vector<proto::CameraReply>& replies){
    // Mascaramento completo (toda câmera com última resposta válida) é degradado.
    // Fail-fast, ou mascaramento sem resposta válida para alguma câmera, é falha.
    for (const proto::CameraReply& reply : replies){
        if (!reply.success) return ResponseCode::FAILURE;
    }
    return replies.empty() ? ResponseCode::FAILURE : ResponseCode::DEGRADED;
}

CircuitBreakerState CircuitBreaker::get_state() const{
    return m_policy.state();
}

void CircuitBreaker::set_camera_caller(Ptr<CameraCallService> camera_caller){
    m_camera_caller = camera_caller;
}

} // namespace ns3