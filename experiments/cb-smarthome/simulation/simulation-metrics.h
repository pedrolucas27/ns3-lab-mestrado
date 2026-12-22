#ifndef SIMULATION_METRICS_H
#define SIMULATION_METRICS_H

#include <sstream>
#include <string>
#include <map>
#include <iomanip>
#include "ns3/core-module.h"

#include "../models/types.h"

namespace ns3 {

struct RequestRecord {
    int m_request_id;                  // Identificador da requisição.
    Time m_request_at;                 // Momento em que a requisição foi enviada.
    Time m_response_at;                // Momento em que a resposta foi recebida.
    proto::IssReply m_response;  // Resultado retornado para a requisição.

    explicit RequestRecord(int request_id, Time request_at, Time response_at, proto::IssReply response):
    m_request_id(request_id), m_request_at(request_at), m_response_at(response_at), m_response(response) {}
};

// Classe responsável por contabilizar e processar as métricas observáveis do experimento.
class SimulationMetrics {
    private:
        std::vector<RequestRecord> m_records;

        int m_requests_sent = 0;                // Número de requests enviadas.
        int m_requests_success = 0;             // Resultado válido, só com respostas das câmeras.
        int m_requests_degraded = 0;            // Resposta mascarada pelo CB (última resposta válida).
        int m_requests_failed = 0;              // Sem resultado válido (inclui fail-fast do CB).

        double m_tx_success = 0;                // Taxa de requisições processadas com sucesso.
        double m_tx_failed = 0;                 // Taxa de requisições que tiveram como retorno falha.
        double m_tx_degraded = 0;               // Taxa de requisições que tiveram resposta degradada.

        double m_rt_mean_ms = 0;                // Tempo médio de resposta das requisições respondidas (ms).
        double m_rt_mean_success_ms = 0;        // Tempo médio das requisições com sucesso (ms).
        double m_rt_mean_degraded_ms = 0;       // Tempo médio das requisições degradadas (ms).
        double m_rt_mean_failed_ms = 0;         // Tempo médio das requisições com falha respondida (ms).

        Time m_experiment_start;                // Instante em que o experimeto iniciou.
        Time m_experiment_end;                  // Instante em que o experimento foi encerrado.
        double m_experiment_duration_ms = 0;    // Duração do experimento.

        Time m_pending_sent_at;                 // Instante de envio da requisição pendente.

        Time m_downtime;                        // Tempo acumulado de indisponibilidade.
        Time m_outage_start;                    // Instante em que começou a indisponibilidade.
        bool m_service_available = true;        // Estado atual do serviço.

        double m_uptime_ms = 0;                 // Tempo de disponibilidade.
        double m_downtime_ms = 0;               // Tempo de indisponibilidade.
        double m_availability = 0;              // Disponibilidade.
        double m_unavailability = 0;            // Indisponibilidade.

    public:
        static std::string csv_header() {
            return  "req_enviadas,req_sucesso,req_degradadas,req_falha,"
                    "tx_req_sucesso,tx_req_degradadas,tx_req_falha,"
                    "tr_medio_ms,tr_medio_sucesso_ms,tr_medio_degradadas_ms,tr_medio_falha_ms,duracao_experimento_ms,"
                    "tempo_disponibilidade_ms,tempo_indisponibilidade_ms,disponibilidade,indisponibilidade";
        }

        std::string csv_row() const {
            std::ostringstream row;
            row << std::fixed << std::setprecision(3);
            row << m_requests_sent << "," << m_requests_success << "," << m_requests_degraded << "," << m_requests_failed << ","
                << m_tx_success << "," << m_tx_degraded << "," << m_tx_failed << ","
                << m_rt_mean_ms << "," << m_rt_mean_success_ms << ","
                << m_rt_mean_degraded_ms << "," << m_rt_mean_failed_ms << "," << m_experiment_duration_ms << "," 
                << m_uptime_ms << "," << m_downtime_ms << "," << m_availability << "," << m_unavailability;

            return row.str();
        }

        // Registra o iniciou do experimento.
        void start_experiment(Time start){
            m_experiment_start = start;
            m_downtime = Seconds(0);
            m_service_available = true;
        }
        
        // Registra o fim do experimento.
        void finish_experiment(Time end){
            m_experiment_end = end;
            mark_service_available(end);
        }

        // Registra o envio de uma requisição ao ISS.
        void add_request_sent() {
            if(m_requests_sent == 0){
                start_experiment(Simulator::Now());
            }
            m_requests_sent++;
        }

        // Registra o início de um período de indisponibilidade.
        void mark_service_unavailable(Time at) {
            if (m_service_available) {
                m_outage_start = at;
                m_service_available = false;
            }
        }

        // Registra o fim de um período de indisponibilidade.
        void mark_service_available(Time at) {
            if (!m_service_available) {
                m_downtime += (at - m_outage_start);
                m_service_available = true;
            }
        }

        // Registra a resposta e o tempo de resposta de cada requisição recebida pelo ISS.
        void record_request(Time request_at, Time response_at, proto::IssReply response){
            RequestRecord record {response.request_id, request_at, response_at, response};
            m_records.push_back(record);

            if(response.code == ResponseCode::FAILURE){
                mark_service_unavailable(response_at);
            } else {
                mark_service_available(response_at);
            }
        }

        // Calcula o intervalo de duração entre dois instantes (ms).
        double calculate_duration(Time start_at, Time end_at) {
            return (end_at - start_at).GetSeconds() * 1000.0;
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
                double response_time = calculate_duration(record.m_request_at, record.m_response_at);
                switch (record.m_response.code){
                    case ResponseCode::SUCCESS:
                        m_requests_success++;
                        sum_time_success += response_time;
                        break;
                    case ResponseCode::DEGRADED:
                        m_requests_degraded++;
                        sum_time_degraded += response_time;
                        break;
                    case ResponseCode::FAILURE:
                        m_requests_failed++;
                        sum_time_failed += response_time;
                        break;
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

            m_experiment_duration_ms = calculate_duration(m_experiment_start, m_experiment_end);
            
            m_downtime_ms = m_downtime.GetSeconds() * 1000.0;
            m_uptime_ms = m_experiment_duration_ms - m_downtime_ms;

            // Calcula a disponibilidade e indisponibilidade.
            if (m_experiment_duration_ms > 0) {
                m_availability = m_uptime_ms / m_experiment_duration_ms;
                m_unavailability = m_downtime_ms / m_experiment_duration_ms;
            }
        }
};

} // namespace ns3

#endif // SIMULATION_METRICS_H