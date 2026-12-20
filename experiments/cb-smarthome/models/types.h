#ifndef CB_SMARTHOME_TYPES_H
#define CB_SMARTHOME_TYPES_H

// Tipos de dados do experimento, centralizados por categoria:
//
//   1. Enumerações ............ estados e modos de implantação
//   2. Mensagens do protocolo . structs serializadas na rede (namespace proto)
//   3. Dados de domínio ....... valores trocados entre os componentes
//   4. Callbacks .............. continuações das chamadas assíncronas
//   5. Estado interno ......... registros de chamadas/ciclos em andamento
//   6. Configuração ........... parâmetros lidos dos datasets CSV

#include "ns3/address.h"
#include "ns3/event-id.h"

#include "../simulation/protocol.h"

#include <functional>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace ns3 {

// Estado do circuito.
enum class CircuitBreakerState {
    CLOSED,
    OPEN,
    HALF_OPEN
};

// Resultado de uma chamada individual.
enum class CallOutcome {
    SUCCESS,
    FAILURE
};

// Onde o Circuit Breaker está implantado.
enum class BreakerDeployment {
    NONE,
    CALLER_NODE,
    GATEWAY_NODE
};

namespace proto {

// --- REQ (EES -> ISS, ISS -> CS e ISS -> GW) --------------------------------
struct Request {
    int request_id;

    Request() : request_id(0) {}
    explicit Request(int id) : request_id(id) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_REQ << FIELD_SEP << request_id;
        return out.str();
    }

    // Retorna false se malformada; out fica indefinido nesse caso.
    static bool parse(const std::string& payload, Request& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() != REQ_FIELDS || f[0] != TAG_REQ) return false;
        return to_uint(f[1], out.request_id);
    }
};

// --- RES (CS -> ISS/Gateway) ------------------------------------------------
// Estrutura de resposta à solicitação do ISS/Gateway.
struct CameraReply {
    int         request_id;         // Identificador da requisição.
    bool        success;            // Status do processamento e da transmissão.
    std::string image_id;           // Identificador da imagem.
    double      timestamp;          // Instante da captura da imagem.
    std::string location;           // Ambiente ao qual a câmera está associada.

    CameraReply() : request_id(0), success(false), timestamp(-1.0) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_RES
            << FIELD_SEP << request_id
            << FIELD_SEP << (success ? 1 : 0)
            << FIELD_SEP << sanitize(image_id)
            << FIELD_SEP;
        if (success) out << format_time(timestamp);
        out << FIELD_SEP << sanitize(location);
        return out.str();
    }

    static bool parse(const std::string& payload, CameraReply& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() != CAMERA_RES_FIELDS || f[0] != TAG_RES) return false;
        if (!to_uint(f[1], out.request_id))              return false;
        if (!to_bool(f[2], out.success))                 return false;
        out.image_id = f[3];
        out.location = f[5];
        if (out.success) {
            if (!to_double(f[4], out.timestamp))         return false;
            if (out.image_id.empty())                    return false;
            if (out.location.empty())                    return false;
        }
        return true;
    }
};

// --- RES (ISS -> EES) -------------------------------------------------------
struct LocationResult {
    int         request_id;         // Identificador da requisição do EES.
    bool        success;
    std::string location;           // "Onde o morador" foi visto, resultado da computação.
    bool        degraded_result;    // Se a resposta da requisição do fallback aplicado pelo CB.

    LocationResult()
        : request_id(0), success(false), degraded_result(false) {}
        
    LocationResult(int id, bool success, bool degraded, std::string location = "")
    : request_id(id), success(success), location(std::move(location)), degraded_result(degraded) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_RES
            << FIELD_SEP << request_id
            << FIELD_SEP << (success ? 1 : 0)
            << FIELD_SEP << sanitize(location)
            << FIELD_SEP << (degraded_result ? 1 : 0);
        return out.str();
    }

    // Sucesso sem localizacao e rejeitado.
    static bool parse(const std::string& payload, LocationResult& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() != RES_FIELDS || f[0] != TAG_RES)      return false;
        if (!to_uint(f[1], out.request_id))                 return false;
        if (!to_bool(f[2], out.success))                    return false;
        out.location = f[3];
        if (!to_bool(f[4], out.degraded_result))            return false;
        if (out.success && out.location.empty())            return false;
        return true;
    }
};

// --- Status de ciclo --------------------------------------------------------
// Campos comuns a toda resposta de um ciclo de câmeras (local ou via gateway).
struct CycleStatus {
    int  request_id;    // Id da requisição do ISS.
    bool success;       // Todas as câmeras responderam com sucesso.
    bool degraded;      // Resposta produzida pelo fallback (circuito aberto).

    CycleStatus() : request_id(0), success(false), degraded(false) {}
    explicit CycleStatus(int id, bool success = false, bool degraded = false)
        : request_id(id), success(success), degraded(degraded) {}
};

} // namespace proto

// =============================================================================
// 3. Dados de domínio
// =============================================================================

// Metadados de uma imagem capturada pela câmera.
struct MetadataImage {
    std::string image_id;           // Identificador da imagem.
    double      timestamp;          // Instante da captura.

    MetadataImage() : timestamp(-1.0) {}
};

// Resultado de um ciclo completo: o que o CB devolve ao ISS por requisição do EES.
struct CameraSetReply : proto::CycleStatus {
    std::vector<proto::CameraReply> replies; // Conjunto de respostas das câmeras.

    // --- SET (Gateway -> ISS) ------------------------------------------------
    // Cabeçalho do ciclo seguido dos campos de cada CameraReply (sem a tag RES).
    std::string serialize() const {
        std::ostringstream out;
        out << proto::TAG_SET
            << proto::FIELD_SEP << request_id
            << proto::FIELD_SEP << (success ? 1 : 0)
            << proto::FIELD_SEP << (degraded ? 1 : 0)
            << proto::FIELD_SEP << replies.size();
        for (const proto::CameraReply& reply : replies) {
            const std::string fields = reply.serialize();   // "RES;<campos>"
            out << proto::FIELD_SEP << fields.substr(fields.find(proto::FIELD_SEP) + 1);
        }
        return out.str();
    }

    static bool parse(const std::string& payload, CameraSetReply& out) {
        static const size_t HEADER = 5;                                  // SET;id;success;degraded;n
        static const size_t PER_CAMERA = proto::CAMERA_RES_FIELDS - 1;   // CameraReply sem a tag.

        std::vector<std::string> f = proto::split(payload);
        if (f.size() < HEADER || f[0] != proto::TAG_SET)  return false;
        if (!proto::to_uint(f[1], out.request_id))        return false;
        if (!proto::to_bool(f[2], out.success))           return false;
        if (!proto::to_bool(f[3], out.degraded))          return false;
        int count = 0;
        if (!proto::to_uint(f[4], count))                 return false;
        if (f.size() != HEADER + PER_CAMERA * static_cast<size_t>(count)) return false;

        out.replies.assign(count, proto::CameraReply());
        for (int i = 0; i < count; ++i) {
            std::string camera = proto::TAG_RES;            // Remonta o RES da câmera e reusa o parse dela.
            for (size_t k = 0; k < PER_CAMERA; ++k) camera += proto::FIELD_SEP + f[HEADER + i * PER_CAMERA + k];
            if (!proto::CameraReply::parse(camera, out.replies[i])) return false;
        }
        return true;
    }
};

// =============================================================================
// 4. Callbacks
// =============================================================================

// Resultado bruto de uma chamada individual (RemoteCallService).
using CallResultCallback = std::function<void(bool timed_out, const proto::CameraReply& reply)>;

// Resultado de um ciclo de câmeras (CircuitBreaker).
using CycleCallback = std::function<void(const CameraSetReply&)>;

// =============================================================================
// 5. Estado interno das chamadas assíncronas
// =============================================================================

// RemoteCallService: chamada em voo, aguardando resposta ou expiração do prazo.
struct PendingCall {
    CallResultCallback on_result;               // Continuação, invocada exatamente uma vez.
    EventId timeout;                            // Evento de prazo, cancelado se a resposta chegar.
};

// Representa e estrutura de um ciclo de chamdas a camera
struct CallCycle {
    int request_id_sender;                      // Id referente a requisição do remetente (EES, ISS)
    std::vector<proto::CameraReply> replies;    // Resposta de cada câmera, por índice.
    int outstanding;                            // Câmeras que ainda não responderam.
    std::vector<int> in_flight;                 // Chamadas em voo, canceladas se o ciclo terminar antes.
};

// CircuitBreaker: ciclo em andamento, uma requisição do ISS e as chamadas que ela gerou.
struct PendingCycle {
    int request_id;                             // Id da requisição referente ao ISS.
    CycleCallback on_reply;                     // Continuação, invocada ao fim do ciclo.
    std::vector<proto::CameraReply> replies;    // Resposta de cada câmera, por índice.
    int outstanding;                            // Câmeras que ainda não responderam.
    std::vector<int> in_flight;                 // Chamadas em voo, canceladas se o ciclo terminar antes.
};

// ISS: ciclo do caminho direto, sem CB, uma requisição do EES e as chamadas que ela gerou.
struct DirectCycle {
    int ees_request_id;                         // Id do pedido do EES, devolvido na resposta.
    Address ees_address;                        // Remetente, para onde a resposta volta.
    std::vector<proto::CameraReply> replies;    // Resposta de cada câmera, por índice.
    int outstanding;                            // Câmeras que ainda não responderam.
    std::vector<int> in_flight;                 // Chamadas em voo, canceladas se o ciclo terminar antes.
};

// ISS: requisição encaminhada ao gateway, aguardando o resultado do ciclo.
struct PendingGatewayCall {
    Address ees_address;                        // Remetente, para onde a resposta volta.
    EventId timeout;                            // Prazo de resposta do gateway.
};

// =============================================================================
// 6. Configuração da simulação (linhas dos datasets CSV)
// =============================================================================

// Parâmetros de uma câmera (linha de cameras.csv).
struct CameraConfig {
    int scenario_index;             // Cenário da linha
    std::string camera_id;
    std::string location;
    double initial_energy;          // Energia inicial do buffer (J)
    double energy_capacity;         // Capacidade máxima do buffer (J)
    double energy_per_capture;      // Energia gasta por captura (J)
    double energy_per_transmission; // Energia gasta por transmissão (J)
    double min_energy_threshold;    // Carga mínima para responder (J)
    double harvest_value;           // Energia colhida por ciclo (J)
    double harvest_interval;        // Intervalo entre colheitas (s)
    double recording_interval;      // Intervalo da gravação local (s)
};

// Parâmetros do ISS (linha de iss.csv).
struct IssConfig {
    int scenario_index;             // Cenário da linha
    double camera_timeout;          // Timeout por câmera (s)
};

// Parâmetros do EES (linha de ees.csv).
struct EesConfig {
    int scenario_index;             // Cenário da linha
    int requests_total;             // Total de requisições ao ISS
    double request_interval;        // Intervalo entre requisições (s)
};

// Parâmetros do circuit breaker (linha de circuit-breaker.csv).
struct CircuitBreakerConfig {
    int scenario_index;                 // Cenário da linha
    double open_state_duration;         // Tempo em OPEN (s)
    double window_duration;             // Janela de contagem de falhas (s)
    double failure_rate_threshold;      // Taxa de falha que abre o circuito (0 a 1)
    int minimum_number_of_calls;        // Chamadas mínimas para abrir
    int permitted_calls_in_half_open;   // Sondagens em HALF_OPEN
    std::string fallback;               // "fail_fast" ou "masking"
};

// Combinação de cenários de câmeras, ISS, CB e EES.
struct ScenarioCombination {
    int camera_scenario;            // scenario_index em cameras.csv
    int iss_scenario;               // scenario_index em iss.csv
    int ees_scenario;               // scenario_index em ees.csv
    int cb_scenario = -1;           // scenario_index em circuit-breaker.csv (-1 = sem CB)
};

} // namespace ns3

#endif // CB_SMARTHOME_TYPES_H
