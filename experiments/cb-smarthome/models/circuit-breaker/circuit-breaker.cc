#include "circuit-breaker.h"

#include "ns3/log.h"

#include <utility>

namespace ns3{

NS_LOG_COMPONENT_DEFINE("CircuitBreaker");

CircuitBreaker::CircuitBreaker(
    const CircuitPolicy& policy,
    Ptr<FallbackStrategy> fallback
)
    : m_policy(policy),
    m_fallback(fallback),
    m_next_cycle_id(0)
{}

void CircuitBreaker::start(){
    m_camera_caller->start();
}

void CircuitBreaker::stop(){
    m_camera_caller->stop();
    m_cycles.clear();
}

void CircuitBreaker::call(int request_id, CycleCallback on_reply){
    const int qtd_cameras = m_camera_caller->target_count();      // Quantas respostas o ciclo espera.
    const int cycle_id = ++m_next_cycle_id;                       // Id interno, chave de m_cycles.

    PendingCycle cycle;
    cycle.request_id = request_id;
    cycle.on_reply = std::move(on_reply);
    cycle.replies.assign(qtd_cameras, proto::CameraReply());
    cycle.outstanding = qtd_cameras;
    m_cycles[cycle_id] = std::move(cycle);

    for (int i = 0; i < qtd_cameras; ++i){
        if (m_cycles.find(cycle_id) == m_cycles.end()) break; // Ciclo abortado: não consulta as seguintes.
        dispatch_camera(cycle_id, i);
    }
}

void CircuitBreaker::dispatch_camera(int cycle_id, int camera_index){
    auto it = m_cycles.find(cycle_id);
    if (it == m_cycles.end()) return;

    bool allow = m_policy.allow_request();
    if (!allow){    // Circuito aberto, aplica fallback.
        return fallback_cycle(it);
    }

    const int call_id = m_camera_caller->call(
        camera_index,
        [this, cycle_id, camera_index](bool timed_out, const proto::CameraReply& reply) {
            on_call_result(cycle_id, camera_index, timed_out, reply);
        });

    it = m_cycles.find(cycle_id); // Refeito: o ciclo pode ter terminado durante a chamada.
    if (it != m_cycles.end()){
        it->second.in_flight.push_back(call_id);
    }
}

void CircuitBreaker::on_call_result(int cycle_id, int camera_index, bool timed_out, const proto::CameraReply& reply){
    const bool failed = timed_out || !reply.success;

    // Contabiliza, para cada requisição, o resultado que pode influenciar na abertura do circuito.
    m_policy.record_result(failed ? CallOutcome::FAILURE : CallOutcome::SUCCESS);

    auto it = m_cycles.find(cycle_id); // Nulo se o ciclo já terminou.
    if (it == m_cycles.end()) return;

    if(failed) { return abort_cycle(it); }
    
    // Registra o resultado válido para ser recuperado posteriormente em caso de fallback de masking.
    m_fallback->on_success(m_camera_caller->target_id(camera_index), reply);
    resolve_camera(it, camera_index, reply);
}

void CircuitBreaker::resolve_camera(CycleIterator it, int camera_index, const proto::CameraReply& reply){
    PendingCycle& cycle = it->second;
    cycle.replies[camera_index] = reply;
    cycle.outstanding = cycle.outstanding - 1;

    if (cycle.outstanding == 0){
        complete_cycle(it);
    }
}

void CircuitBreaker::finish_cycle(CycleIterator it, const CameraSetReply& result){
    // Em HALF_OPEN as chamadas em voo são testes: não cancela, a política precisa do resultado.
    if (m_policy.state() != CircuitBreakerState::HALF_OPEN){
        for (int call_id : it->second.in_flight){
            m_camera_caller->cancel(call_id);
        }
    }

    // Após finalizar o ciclo, remove-o de pending e encaminha o resultado ao ISS.
    CycleCallback on_reply = std::move(it->second.on_reply);
    m_cycles.erase(it);
    on_reply(result);
}

void CircuitBreaker::complete_cycle(CycleIterator it) {
    CameraSetReply result;
    result.request_id = it->second.request_id;
    result.success = true;
    result.degraded = false;
    result.replies = it->second.replies;

    finish_cycle(it, result);
}

void CircuitBreaker::fallback_cycle(CycleIterator it){
    const int request_id = it->second.request_id;

    NS_LOG_INFO("CB " << state_name(m_policy.state()) << ": fallback no ciclo " << request_id);

    CameraSetReply result; // O fallback responde pelas câmeras todas.
    result.request_id = request_id;
    result.success = false;
    result.degraded = true;

    for (int i = 0; i < m_camera_caller->target_count(); ++i){
        proto::CameraReply reply = m_fallback->execute(m_camera_caller->target_id(i), request_id);
        result.replies.push_back(reply);
    }

    finish_cycle(it, result);
}

void CircuitBreaker::abort_cycle(CycleIterator it){
    NS_LOG_INFO("CB " << state_name(m_policy.state()) << ": ciclo " << it->second.request_id << " abortado por falha de câmera");

    CameraSetReply result;
    result.request_id = it->second.request_id;
    result.success = false;
    result.degraded = false;   // Fallback só com o circuito aberto.
    result.replies = {};

    finish_cycle(it, result);
}

CircuitBreakerState CircuitBreaker::get_state() const{
    return m_policy.state();
}

void CircuitBreaker::set_camera_caller(Ptr<RemoteCallService> camera_caller){
    m_camera_caller = camera_caller;
}

} // namespace ns3