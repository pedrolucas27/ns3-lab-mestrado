#ifndef SIMULATION_METRICS_H
#define SIMULATION_METRICS_H

#include <sstream>
#include <string>
#include <map>

#include "../models/protocol.h"

namespace ns3 {

// Classe responsável por contabilizar e processar as métricas observáveis do experimento.
class SimulationMetrics {
    private:
        std::map<int, proto::LocationResult> m_results;
        std::map<int, double> m_response_times_ms;

        int m_requests_sent = 0;
        int m_requests_success = 0;     // Resultado válido, só com respostas das câmeras.
        int m_requests_degraded = 0;    // Resposta com ao menos uma resposta de fallback.
        int m_requests_failed = 0;      // Sem resultado válido (inclui requisições sem resposta).

        double m_tx_success = 0;        // Taxa de requisições processadas com sucesso.
        double m_tx_failed = 0;         // Taxa de requisições que tiveram como retorno falha.
        double m_tx_degraded = 0;       // Taxa de requisições que tiveram resposta degradada.

        double m_rt_mean_ms = 0;        // Tempo médio de resposta das requisições (ms).

        Time m_pending_sent_at;         // Instante de envio da requisição pendente.

    public:
        static std::string csv_header() {
            return "req_enviadas,req_sucesso,req_degradadas,req_falha,tx_req_sucesso,tx_req_degradadas,tx_req_falha,tr_medio_ms";
        }

        std::string csv_row() const {
            std::ostringstream row;
            row << m_requests_sent << "," << m_requests_success << "," << m_requests_degraded << "," << m_requests_failed 
            << "," << m_tx_success << "," << m_tx_degraded << "," << m_tx_failed << "," << m_rt_mean_ms;

            return row.str();
        }

        // Registra o envio de uma requisição ao ISS.
        void add_request_sent() {
            m_requests_sent++;
        }

        // Registra a resposta e o tempo de resposta de cada requisição recebida pelo ISS.
        void add_result(int request_id, const proto::LocationResult& reply, double response_time_ms) {
            m_results.insert_or_assign(request_id, reply);
            m_response_times_ms.insert_or_assign(request_id, response_time_ms);
        }

        // Processa as respostas armazenadas após o envio de todas as requisições.
        void process_results() {
            
            // Totaliza métricas básicas
            for (const auto& [request_id, reply] : m_results) {
                if (reply.degraded_result) { m_requests_degraded++; }
                else if (reply.success)    { m_requests_success++; }
                else                       { m_requests_failed++; }
            }

            // Requisições enviadas que nunca receberam resposta contam como falha.
            const int unanswered = m_requests_sent - static_cast<int>(m_results.size());
            if (unanswered > 0) { m_requests_failed += unanswered; }

            // Calcula taxas de distribuição entre os tipos de respostas.
            if (m_requests_sent > 0) {
                const double sent = static_cast<double>(m_requests_sent);
                m_tx_success  = m_requests_success  / sent;
                m_tx_degraded = m_requests_degraded / sent;
                m_tx_failed   = m_requests_failed   / sent;
            }

            // Calcula o tempo médio de respostas das requisições.
            if (!m_response_times_ms.empty()) {
                double sum = 0;
                for (const auto& [request_id, ms] : m_response_times_ms) sum += ms;
                m_rt_mean_ms = sum / m_response_times_ms.size();
            }
        }
};

} // namespace ns3

#endif // SIMULATION_METRICS_H
