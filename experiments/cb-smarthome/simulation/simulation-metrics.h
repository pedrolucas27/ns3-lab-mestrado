#ifndef SIMULATION_METRICS_H
#define SIMULATION_METRICS_H

#include <sstream>
#include <string>
#include <map>

#include "../models/types.h"

namespace ns3 {

struct RequestRecord {
    int m_request_id;                  // Identificador da requisição.
    Time m_request_at;                 // Momento em que a requisição foi enviada.
    Time m_response_at;                // Momento em que a resposta foi recebida.
    proto::LocationResult m_response;  // Resultado retornado para a requisição.

    explicit RequestRecord(int request_id, Time request_at, Time response_at, proto::LocationResult response):
    m_request_id(request_id), m_request_at(request_at), m_response_at(response_at), m_response(response) {}
};

// Classe responsável por contabilizar e processar as métricas observáveis do experimento.
class SimulationMetrics {
    private:
        std::vector<RequestRecord> m_records;

        int m_requests_sent = 0;
        int m_requests_success = 0;         // Resultado válido, só com respostas das câmeras.
        int m_requests_degraded = 0;        // Resposta com ao menos uma resposta de fallback.
        int m_requests_failed = 0;          // Sem resultado válido (inclui requisições sem resposta).

        double m_tx_success = 0;            // Taxa de requisições processadas com sucesso.
        double m_tx_failed = 0;             // Taxa de requisições que tiveram como retorno falha.
        double m_tx_degraded = 0;           // Taxa de requisições que tiveram resposta degradada.

        double m_rt_mean_ms = 0;            // Tempo médio de resposta das requisições respondidas (ms).
        double m_rt_mean_success_ms = 0;    // Tempo médio das requisições com sucesso (ms).
        double m_rt_mean_degraded_ms = 0;   // Tempo médio das requisições degradadas (ms).
        double m_rt_mean_failed_ms = 0;     // Tempo médio das requisições com falha respondida (ms).

        Time m_pending_sent_at;             // Instante de envio da requisição pendente.

    public:
        static std::string csv_header() {
            return "req_enviadas,req_sucesso,req_degradadas,req_falha,"
                   "tx_req_sucesso,tx_req_degradadas,tx_req_falha,"
                   "tr_medio_ms,tr_medio_sucesso_ms,tr_medio_degradadas_ms,tr_medio_falha_ms";
        }

        std::string csv_row() const {
            std::ostringstream row;
            row << m_requests_sent << "," << m_requests_success << "," << m_requests_degraded << "," << m_requests_failed << ","
                << m_tx_success << "," << m_tx_degraded << "," << m_tx_failed << ","
                << m_rt_mean_ms << "," << m_rt_mean_success_ms << ","
                << m_rt_mean_degraded_ms << "," << m_rt_mean_failed_ms;

            return row.str();
        }

        // Registra o envio de uma requisição ao ISS.
        void add_request_sent() {
            m_requests_sent++;
        }

        // Registra a resposta e o tempo de resposta de cada requisição recebida pelo ISS.
        void record_request(Time request_at, Time response_at, proto::LocationResult response){
            RequestRecord record {response.request_id, request_at, response_at, response};
            m_records.push_back(record);
        }

        double calculate_response_time(Time request_at, Time response_at){
            return (response_at - request_at).GetSeconds() * 1000.0;
        }

        // Processa as respostas armazenadas após o envio de todas as requisições.
        void process_results() {
            m_requests_success = m_requests_degraded = m_requests_failed = 0;
            m_tx_success = m_tx_degraded = m_tx_failed = 0;
            m_rt_mean_ms = m_rt_mean_success_ms = m_rt_mean_degraded_ms = m_rt_mean_failed_ms = 0;

            double sum_time_success = 0;
            double sum_time_degraded = 0;
            double sum_time_failed = 0;

            for (const auto& record : m_records){
                double response_time = calculate_response_time(record.m_request_at, record.m_response_at);
                if(record.m_response.degraded_result){
                    m_requests_degraded++;
                    sum_time_degraded += response_time;
                } else if(record.m_response.success){
                    m_requests_success++;
                    sum_time_success += response_time;
                } else {
                    m_requests_failed++;
                    sum_time_failed += response_time;
                }
            }

            // Calcula o tempo médio das respostas por tipo.
            if (m_requests_success > 0) { 
                m_rt_mean_success_ms = sum_time_success / m_requests_success;  
            }
            if (m_requests_degraded > 0) { 
                m_rt_mean_degraded_ms = sum_time_degraded / m_requests_degraded; 
            }
            if (m_requests_failed > 0) { 
                m_rt_mean_failed_ms = sum_time_failed / m_requests_failed;   
            }

            if (!m_records.empty()) {
                m_rt_mean_ms = (sum_time_success + sum_time_degraded + sum_time_failed) / m_records.size();
            }

            // Calcula taxas de distribuição entre os tipos de respostas.
            if (m_requests_sent > 0) {
                const double sent = static_cast<double>(m_requests_sent);
                m_tx_success = m_requests_success / sent;
                m_tx_degraded = m_requests_degraded / sent;
                m_tx_failed = m_requests_failed / sent;
            }
        }
};

} // namespace ns3

#endif // SIMULATION_METRICS_H