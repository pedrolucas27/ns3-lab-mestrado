#ifndef ENERGY_EFFICIENT_SYSTEM_H
#define ENERGY_EFFICIENT_SYSTEM_H

#include "ns3/node.h"
#include "ns3/ptr.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"
#include "ns3/nstime.h"
#include "ns3/event-id.h"
#include "ns3/core-module.h"

#include "integrated-surveillance-system.h"
#include "../../simulation/simulation-metrics.h"


namespace ns3 {

// Classe que representa um sistema de eficiência energética (EES) que interage com o ISS para otimizar o consumo de energia em uma casa inteligente.
class EnergyEfficientSystem : public SimpleRefCount<EnergyEfficientSystem> {

    private:
        Ptr<Node> m_node;                                           // Nó associado ao componente na rede.
        Ptr<Socket> m_socket;                                       // Socket UDP cliente para enviar requisições ao ISS.
        Ptr<IntegratedSurveillanceSystem> m_integrated_system;      // ISS associado.
        SimulationMetrics& m_metrics;                               // Métricas da execução.

        int m_requests_total;                                       // Número de requisições enviadas ao ISS.
        double m_request_interval;                                  // Intervalo entre requisições enviadas ao ISS.
        int m_requests_sent;                                        // Contador de requisições enviadas.
        
        int m_pending_request_id;                                   // ID da requisição em voo (0 = nenhuma).
        Time m_pending_sent_at;                                     // Instante de envio da requisição pendente.

        EventId m_send_event;                                       // Evento agendado para enviar a próxima requisição.

        void send_request();                                        // Envia uma requisição e agenda a próxima

        void handle_response(Ptr<Socket> socket);                   // Callback: recebe a resposta do ISS

    public:
        EnergyEfficientSystem(
            Ptr<Node> node,
            Ptr<IntegratedSurveillanceSystem> integrated_system,
            int requests_total,
            double request_interval,
            SimulationMetrics& metrics
        );

        void start();                                                   // Inicializa o sistema de eficiência energética, incluindo a configuração do socket e agendamento de eventos.

        void stop();                                                    // Para o sistema de eficiência energética, incluindo o fechamento do socket.
};

} // namespace ns3

#endif // ENERGY_EFFICIENT_SYSTEM_H