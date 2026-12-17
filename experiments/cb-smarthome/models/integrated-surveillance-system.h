#ifndef INTEGRATED_SURVEILLANCE_SYSTEM_H
#define INTEGRATED_SURVEILLANCE_SYSTEM_H

#include "ns3/ptr.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"
#include "ns3/address.h"
#include "ns3/ipv4-address.h"
#include "ns3/event-id.h"
#include "camera-system.h"
#include "protocol.h"
#include "circuit-breaker.h"
#include "simulation-metrics.h"

#include <vector>
#include <map>

namespace ns3 {

// Resultado da computação do ISS sobre os dados das câmeras.
struct SurveillanceResult {
    bool        success;                // Houve dado suficiente para determinar a localização.
    std::string location;               // Ambiente onde o morador foi visto por último.
    double      last_seen;              // Timestamp da captura que determinou a localização.
    int         cameras_reporting;      // Quantas câmeras contribuíram para o resultado.

    SurveillanceResult() : success(false), last_seen(-1.0), cameras_reporting(0) {}
};

// Estado de uma requisição do EES que ainda está sendo atendida.
// - Como as chamadas são assíncronas, as respostas chegam em eventos posteriores, então o atendimento não cabe numa única chamada.
struct PendingRequest {
    Address ees_address;                            // Endereço do EES, para onde a resposta será enviada.
    size_t  next_camera;                            // Índice da câmera sendo consultada agora (0, 1, 2...).
    EventId timeout;                                // Evento agendado que expira a espera pela câmera atual.
    std::vector<proto::CameraReply> replies;        // Respostas já colhidas nesta requisição.
};

// Sistema Integrado de Vigilância (ISS) - atende o EES consumindo os serviços das câmeras (CSs).
class IntegratedSurveillanceSystem : public SimpleRefCount<IntegratedSurveillanceSystem> {

    private:
        Ptr<Node> m_node;                                   // Nó associado ao ISS na rede.
        Ptr<Socket> m_server_socket;                        // Socket que atende o canal com o EES.
        Ptr<Socket> m_client_socket;                        // Socket que atende o canal com as câmeras (CSs).
        std::vector<Ptr<CameraSystem>> m_camera_systems;    // Lista de câmeras associadas ao sistema de vigilância (ISS).
        std::vector<Ipv4Address> m_camera_addresses;        // Endereço das câmeras na rede, na mesma ordem de m_camera_systems.
        std::vector<uint16_t> m_camera_ports;               // Porta de cada câmera (ou do gateway que a representa).
        Ptr<Node> m_gateway;                                // Se definido, as câmeras são chamadas via gateway.

        double m_camera_timeout;                            // Tempo máximo de espera pela resposta de uma câmera (s).

        int m_next_camera_request_id;                       // Contador que gera o camera_request_id de cada pedido às câmeras.

        std::map<int, PendingRequest> m_pending;            // Requisições do EES em atendimento, indexadas pelo request_id do EES.
        std::map<int, int> m_camera_to_request;             // camera_request_id -> request_id do EES que o originou.

        Ptr<SimulationMetrics> m_metrics;                   // Coletor de métricas (opcional).
        Ptr<CircuitBreaker> m_circuit_breaker;              // Circuit Breaker - elemento inserido no cenário onde se encaixa no nó chamador
        
        void handle_request(Ptr<Socket> socket);            // Callback: recebe uma requisição do EES e abre o atendimento.
        void handle_response(Ptr<Socket> socket);           // Callback: recebe a resposta de uma câmera e avança o atendimento.

        void query_next_camera(int ees_request_id);         // Consulta a próxima câmera da sequência, ou encerra se acabaram.
        void on_camera_timeout(int ees_request_id, int camera_request_id);          // A câmera não respondeu a tempo.
        void on_camera_failure(int ees_request_id, FailureCause cause);             // Usa o fallback do CB ou aborta o atendimento.
        void accept_reply(int ees_request_id, const proto::CameraReply& reply);     // Guarda a resposta e segue para a próxima câmera.
        void finish_request(int ees_request_id, const SurveillanceResult& result);  // Encerra o atendimento e responde ao EES. Único ponto de resposta.

        // Agrega as respostas colhidas em UMA requisição e determina a localização do morador: vence a captura com timestamp mais recente.
        SurveillanceResult compute_results(const std::vector<proto::CameraReply>& replies);

    public:
        static const int ISS_SERVER_PORT = 8000;            // Porta em que o ISS atende as requisições do EES.

        IntegratedSurveillanceSystem(
            Ptr<Node> node,                                 // Nó da rede onde o ISS executa.
            std::vector<Ptr<CameraSystem>>& camera_systems, // Câmeras, NA ORDEM em que devem ser consultadas.
            double camera_timeout                           // Espera máxima por câmera, em segundos (0.2 = 200 ms do artigo).
        );

        void start();                                       // Cria e liga os sockets e resolve os endereços das câmeras.
        void stop();                                        // Cancela os timeouts pendentes e fecha os sockets.

        Ptr<Node> get_node();                               // Retorna o nó associado ao ISS.

        void set_circuit_breaker(Ptr<CircuitBreaker> circuit_breaker);   // Método que adiciona o CB no ISS
        
        void set_gateway(Ptr<Node> gateway);                             // Método que adiciona o nó gateway no ISS

        void set_metrics(Ptr<SimulationMetrics> metrics) { m_metrics = metrics; }   // Liga o coletor de métricas
};

} // namespace ns3

#endif // INTEGRATED_SURVEILLANCE_SYSTEM_H