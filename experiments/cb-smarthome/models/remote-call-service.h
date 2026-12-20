#ifndef REMOTE_CALL_SERVICE_H
#define REMOTE_CALL_SERVICE_H

#include "ns3/event-id.h"
#include "ns3/ipv4-address.h"
#include "ns3/node.h"
#include "ns3/nstime.h"
#include "ns3/simple-ref-count.h"
#include "ns3/socket.h"

#include "components/camera-system.h"
#include "protocol.h"

#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace ns3{

// Resultado bruto de uma chamada individual.
using CallResultCallback = std::function<void(bool timed_out, const proto::CameraReply& reply)>;

// Serviço que faz a gestão das requests e o tratamento assincrono.
class RemoteCallService : public SimpleRefCount<RemoteCallService>{
  public:
    RemoteCallService(
        Ptr<Node> node,                                
        const std::vector<Ptr<CameraSystem>>& targets,
        Time timeout
    );                                 

    /// Abre o socket e resolve os endereços dos alvos.
    void start();

    /// Cancela os prazos pendentes e fecha o socket.
    void stop();

    /// Envia um pedido ao alvo. Devolve o id da chamada, aceito por cancel().
    int call(int target_index, CallResultCallback on_result);

    /// Cancela uma chamada em voo. Id desconhecido ou já concluído é ignorado.
    void cancel(int call_id);

    int target_count() const;

    /// Identificador do alvo, usado por quem precisa de uma chave estável.
    std::string target_id(int target_index) const;

  private:
    /// Chamada em voo, aguardando resposta ou expiração do prazo.
    struct PendingCall{
        CallResultCallback on_result; // Continuação, invocada exatamente uma vez.
        EventId timeout;              // Evento de prazo, cancelado se a resposta chegar.
    };

    void handle_response(Ptr<Socket> socket);
    void on_timeout(int call_id);

    Ptr<Node> m_node;                          // Nó do ns-3 de onde as chamadas partem.
    std::vector<Ptr<CameraSystem>> m_targets;  // Alvos, indexados por target_index.
    std::vector<Ipv4Address> m_addresses;      // Endereço de cada alvo, resolvido em start().
    Ptr<Socket> m_socket;                      // Socket UDP usado para falar com os alvos.
    Time m_timeout;                            // Prazo máximo de resposta de um alvo.
    int m_next_call_id;                        // Gerador do id que correlaciona pedido e resposta.
    std::map<int, PendingCall> m_calls;        // Chamadas em voo, indexadas pelo call_id.
};

} // namespace ns3

#endif // REMOTE_CALL_SERVICE_H
