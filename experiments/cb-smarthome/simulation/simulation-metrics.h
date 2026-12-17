#ifndef SIMULATION_METRICS_H
#define SIMULATION_METRICS_H

#include "ns3/nstime.h"
#include "ns3/simple-ref-count.h"
#include "ns3/simulator.h"

#include <cmath>
#include <iomanip>
#include <map>
#include <set>
#include <sstream>
#include <string>

namespace ns3 {

// Métricas de uma execução, coletadas fora da rede (não alteram o tráfego).
class SimulationMetrics : public SimpleRefCount<SimulationMetrics> {
public:
    // Classificação de cada requisição ao ser encerrada pelo ISS (uma única categoria).
    int requests_sent = 0;           // Enviadas pelo EES
    int requests_success = 0;        // Atendidas sem passar pelo circuito aberto
    int requests_failed = 0;         // Falharam sem passar pelo circuito aberto
    int requests_open_served = 0;    // Passaram pelo circuito aberto e o fallback entregou resposta
    int requests_open_failed = 0;    // Passaram pelo circuito aberto e não houve resposta substituta

    // EES enviou a requisição.
    void on_sent(int id) {
        Time now = Simulator::Now();
        if (m_has_slot) close_slot(now);
        if (requests_sent++ == 0) m_start = now;
        m_sent_at[id] = now;
        m_slot = Slot{now, false, now, SUCCESS};
        m_has_slot = true;
    }

    // Causa de falha por chamada à câmera, quando o CB fica fora do ISS (no gateway).
    // A resposta que chega ao ISS só traz success = 0, sem a causa; quem aplica o CB
    // registra a causa aqui, pelo id da chamada do ISS, e o ISS a recupera ao receber
    // a resposta. Com o CB dentro do ISS a causa já é conhecida e estes métodos não são usados.

    // O CB barrou a chamada à câmera: circuito aberto, a câmera não foi chamada.
    void on_open_circuit_call(int call_id) { m_open_calls.insert(call_id); }

    // ISS: a chamada foi barrada pelo circuito aberto? Consome o registro.
    bool take_open_circuit_call(int call_id) { return m_open_calls.erase(call_id) > 0; }

    // A câmera não respondeu dentro do timeout de quem a chamou.
    void on_timeout_call(int call_id) { m_timeout_calls.insert(call_id); }

    // ISS: a falha recebida foi um timeout da câmera? Consome o registro.
    bool take_timeout_call(int call_id) { return m_timeout_calls.erase(call_id) > 0; }

    // Ao menos uma chamada desta requisição do EES foi barrada pelo circuito aberto.
    void on_open_circuit(int id) { m_open.insert(id); }

    // ISS abortou a requisição sem resposta substituta; by_timeout indica se a causa foi o estouro do timeout.
    void on_aborted(int id, bool by_timeout) { if (by_timeout) m_timeout.insert(id); }

    // ISS encerrou a requisição: classifica em uma única categoria.
    void on_finished(int id, bool success) {
        if (!m_open.count(id)) (success ? requests_success : requests_failed)++;
        else (success ? requests_open_served : requests_open_failed)++;
    }

    // EES recebeu a resposta.
    void on_replied(int id, bool success) {
        Time now = Simulator::Now();
        double rt = (now - m_sent_at[id]).GetMilliSeconds();
        m_end = now;

        m_completed++;
        m_rt_sum += rt;
        m_rt_sumsq += rt * rt;

        Outcome outcome = success ? SUCCESS : (m_timeout.count(id) ? TIMEOUT : FAIL_FAST);
        if (success) {
            m_success++;
            m_rt_success_sum += rt;
        } else {
            m_failures.add(now);
            if (outcome == TIMEOUT) m_timeout_failures.add(now);
            else m_failfast++;
        }

        if (m_has_slot && m_slot.send == m_sent_at[id]) {
            m_slot.replied = true;
            m_slot.reply = now;
            m_slot.outcome = outcome;
        }
    }

    static std::string csv_header() {
        return "req_enviadas,req_sucesso,req_falha,req_aberto_atendidas,req_aberto_falha,"
               "disponibilidade,t_experimento_ms,t_sucesso_ms,t_erro_ms,t_indisponivel_ms,"
               "req_respondidas,resposta_media_ms,resposta_desvio_ms,resposta_sucesso_media_ms,"
               "falhas_total,falhas_timeout,falhas_rapidas,falhas_pct,mtbf_ms,mtbf_timeout_ms,taxa_falhas_por_s";
    }

    std::string csv_row() {
        if (m_has_slot) {
            close_slot(m_end);
            m_has_slot = false;
        }

        double t_e = (m_end - m_start).GetMilliSeconds();
        // Disponibilidade = T_sucesso / T: só conta o tempo em que o EES recebeu um resultado válido.
        double avg = m_completed ? m_rt_sum / m_completed : 0.0;
        double std = m_completed ? std::sqrt(std::max(0.0, m_rt_sumsq / m_completed - avg * avg)) : 0.0;

        std::ostringstream row;
        row << std::fixed << std::setprecision(3);
        row << requests_sent << "," << requests_success << "," << requests_failed << ","
            << requests_open_served << "," << requests_open_failed << ","
            << (t_e > 0 ? m_t_success / t_e : 0.0) << "," << t_e << ","
            << m_t_success << "," << m_t_error << "," << m_t_unavailable << ","
            << m_completed << "," << avg << "," << std << ","
            << (m_success ? m_rt_success_sum / m_success : 0.0) << ","
            << m_failures.count << "," << m_timeout_failures.count << "," << m_failfast << ","
            << (requests_sent ? 100.0 * m_failures.count / requests_sent : 0.0) << ","
            << m_failures.mtbf() << "," << m_timeout_failures.mtbf() << ","
            << (t_e > 0 ? m_failures.count / (t_e / 1000.0) : 0.0);
        return row.str();
    }

private:
    enum Outcome { SUCCESS, FAIL_FAST, TIMEOUT };

    // Intervalo entre dois envios do EES, atribuído ao resultado da requisição.
    struct Slot {
        Time send;
        bool replied;
        Time reply;
        Outcome outcome;
    };

    // Instantes das falhas, para o MTBF.
    struct FailureSeries {
        int count = 0;
        Time first, last;
        void add(Time t) { if (count++ == 0) first = t; last = t; }
        double mtbf() const { return count > 1 ? (last - first).GetMilliSeconds() / double(count - 1) : 0.0; }
    };

    // Distribui o intervalo [envio, end) entre sucesso, erro e indisponível.
    void close_slot(Time end) {
        double total = std::max(0.0, double((end - m_slot.send).GetMilliSeconds()));
        if (!m_slot.replied) {
            m_t_unavailable += total;                 // Sem resposta: cliente sem serviço
        } else if (m_slot.outcome == SUCCESS) {
            m_t_success += total;
        } else if (m_slot.outcome == FAIL_FAST) {
            m_t_error += total;
        } else {
            double blocked = (m_slot.reply - m_slot.send).GetMilliSeconds();
            m_t_unavailable += blocked;               // Travado aguardando o timeout
            m_t_error += std::max(0.0, total - blocked);
        }
    }

    std::map<int, Time> m_sent_at;   // Instante de envio por requisição
    std::set<int> m_open;            // Requisições que passaram pelo circuito aberto
    std::set<int> m_open_calls;      // Chamadas à câmera barradas pelo circuito aberto (id da chamada do ISS)
    std::set<int> m_timeout_calls;   // Chamadas à câmera que estouraram o timeout (id da chamada do ISS)
    std::set<int> m_timeout;         // Requisições abortadas por timeout

    Time m_start, m_end;             // Primeiro envio e última resposta do EES
    Slot m_slot;                     // Intervalo da requisição corrente
    bool m_has_slot = false;

    double m_t_success = 0.0;        // T_sucesso (ms)
    double m_t_error = 0.0;          // T_erro (ms)
    double m_t_unavailable = 0.0;    // T_U (ms)

    int m_completed = 0;             // Respostas recebidas pelo EES
    int m_success = 0;               // Respostas válidas (inclui masking)
    int m_failfast = 0;              // Falhas notificadas de imediato
    double m_rt_sum = 0.0, m_rt_sumsq = 0.0, m_rt_success_sum = 0.0;   // Tempos de resposta (ms)

    FailureSeries m_failures;        // Todas as falhas
    FailureSeries m_timeout_failures;  // Só falhas por timeout
};

} // namespace ns3

#endif // SIMULATION_METRICS_H
