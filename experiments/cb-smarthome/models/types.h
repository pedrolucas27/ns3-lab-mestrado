#ifndef CB_SMARTHOME_TYPES_H
#define CB_SMARTHOME_TYPES_H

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

// Código de resposta de uma requisição de imagens (CB/Gateway -> ISS e ISS -> EES).
enum class ResponseCode : int {
    SUCCESS  = 0,   // Processada com sucesso: todas as câmeras responderam.
    FAILURE  = 1,   // Sem resultado válido (falha de câmera, timeout ou fail-fast do CB).
    DEGRADED = 2    // Resultado produzido pelo mascaramento do CB (última resposta válida).
};

inline std::string response_code_name(ResponseCode code) {
    switch (code) {
        case ResponseCode::SUCCESS:  return "SUCCESS";
        case ResponseCode::FAILURE:  return "FAILURE";
        case ResponseCode::DEGRADED: return "DEGRADED";
    }
    return "UNKNOWN";
}

// Onde o Circuit Breaker está implantado.
enum class BreakerDeployment {
    NONE,
    CALLER_NODE,
    GATEWAY_NODE
};

namespace proto {

inline int to_int(ResponseCode code) { return static_cast<int>(code); }

inline bool to_code(const std::string& text, ResponseCode& out) {
    int value = 0;
    if (!to_uint(text, value)) return false;
    switch (static_cast<ResponseCode>(value)) {
        case ResponseCode::SUCCESS:
        case ResponseCode::FAILURE:
        case ResponseCode::DEGRADED:
            out = static_cast<ResponseCode>(value);
            return true;
    }
    return false;
}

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

    CameraReply() : request_id(0), success(false), timestamp(-1.0) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_RES
            << FIELD_SEP << request_id
            << FIELD_SEP << (success ? 1 : 0)
            << FIELD_SEP << sanitize(image_id)
            << FIELD_SEP;
        if (success) out << format_time(timestamp);
        return out.str();
    }

    static bool parse(const std::string& payload, CameraReply& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() != CAMERA_RES_FIELDS || f[0] != TAG_RES) return false;
        if (!to_uint(f[1], out.request_id))              return false;
        if (!to_bool(f[2], out.success))                 return false;
        out.image_id = f[3];
        if (out.success) {
            if (!to_double(f[4], out.timestamp))         return false;
            if (out.image_id.empty())                    return false;
        }
        return true;
    }
};

// --- RES (ISS -> EES) -------------------------------------------------------
struct IssReply {
    int          request_id;        // Identificador da requisição do EES.
    ResponseCode code;              // Sucesso, falha ou degradada (mascaramento do CB).

    IssReply()
        : request_id(0), code(ResponseCode::FAILURE) {}

    IssReply(int id, ResponseCode code)
        : request_id(id), code(code) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_RES
            << FIELD_SEP << request_id
            << FIELD_SEP << to_int(code);
        return out.str();
    }

    static bool parse(const std::string& payload, IssReply& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() != RES_FIELDS || f[0] != TAG_RES)  return false;
        if (!to_uint(f[1], out.request_id))             return false;
        if (!to_code(f[2], out.code))                   return false;
        return true;
    }
};

// --- Status do pedido de imagens --------------------------------------------
// Campos comuns ao resultado de um pedido de imagens (local ou via gateway).
struct ImagesStatus {
    int          request_id;    // Id da requisição do ISS.
    ResponseCode code;          // Sucesso, falha (inclui fail-fast) ou degradada (mascaramento).

    ImagesStatus() : request_id(0), code(ResponseCode::FAILURE) {}
    explicit ImagesStatus(int id, ResponseCode code = ResponseCode::FAILURE)
        : request_id(id), code(code) {}
};

} // namespace proto

// Metadados de uma imagem capturada pela câmera.
struct MetadataImage {
    std::string image_id;           // Identificador da imagem.
    double      timestamp;          // Instante da captura.

    MetadataImage() : timestamp(-1.0) {}
};

// Resultado de um pedido de imagens a todas as câmeras: o que o CB devolve ao ISS por requisição do EES.
struct CameraSetReply : proto::ImagesStatus {
    std::vector<proto::CameraReply> replies; // Conjunto de respostas das câmeras.

    // --- SET (Gateway -> ISS) ------------------------------------------------
    // Cabeçalho com o código de resposta, seguido dos campos de cada CameraReply (sem a tag RES).
    std::string serialize() const {
        std::ostringstream out;
        out << proto::TAG_SET
            << proto::FIELD_SEP << request_id
            << proto::FIELD_SEP << proto::to_int(code)
            << proto::FIELD_SEP << replies.size();
        for (const proto::CameraReply& reply : replies) {
            const std::string fields = reply.serialize();   // "RES;<campos>"
            out << proto::FIELD_SEP << fields.substr(fields.find(proto::FIELD_SEP) + 1);
        }
        return out.str();
    }

    static bool parse(const std::string& payload, CameraSetReply& out) {
        static const size_t HEADER = 4;                                  // SET;id;code;n
        static const size_t PER_CAMERA = proto::CAMERA_RES_FIELDS - 1;   // CameraReply sem a tag.

        std::vector<std::string> f = proto::split(payload);
        if (f.size() < HEADER || f[0] != proto::TAG_SET)  return false;
        if (!proto::to_uint(f[1], out.request_id))        return false;
        if (!proto::to_code(f[2], out.code))              return false;
        int count = 0;
        if (!proto::to_uint(f[3], count))                 return false;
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


// Resultado bruto de uma chamada individual (CameraCallService).
using CallResultCallback = std::function<void(bool timed_out, const proto::CameraReply& reply)>;

// Recebe o resultado de um pedido de imagens a todas as câmeras (ISS e CircuitBreaker).
using ImagesCallback = std::function<void(const CameraSetReply&)>;


// CameraCallService: chamada em voo, aguardando resposta ou expiração do prazo.
struct PendingCall {
    CallResultCallback on_result;               // Continuação, invocada exatamente uma vez.
    EventId timeout;                            // Evento de prazo, cancelado se a resposta chegar a tempo.
};

// Pedido de imagens em andamento: reúne as respostas de todas as câmeras para uma requisição do EES.
struct PendingImageRequest {
    int request_id;                             // Id da requisição do EES que originou o pedido.
    ImagesCallback on_reply;                    // Quem recebe o resultado, invocado uma única vez. Vazio = pedido encerrado.
    std::vector<proto::CameraReply> replies;    // Resposta de cada câmera, por índice.
    int outstanding;                            // Câmeras que ainda não responderam.

    PendingImageRequest(int request_id, int camera_count, ImagesCallback on_reply)
        : request_id(request_id), on_reply(std::move(on_reply)), replies(camera_count), outstanding(camera_count) {}

    // Indica se o resultado já foi entregue. Chamadas ainda em voo podem terminar depois disso.
    bool finished() const { return !on_reply; }

    // Encerra o pedido e entrega o resultado a quem o fez.
    void finish(ResponseCode code, std::vector<proto::CameraReply> result) {
        CameraSetReply reply;
        reply.request_id = request_id;
        reply.code = code;
        reply.replies = std::move(result);

        // Esvazia on_reply antes de invocar, para o pedido já constar como encerrado.
        ImagesCallback callback = std::move(on_reply);
        on_reply = nullptr;
        callback(reply);
    }

    // Registra o resultado de uma câmera: uma falha encerra o pedido; a última resposta o completa.
    void add_result(int camera_index, bool failed, const proto::CameraReply& reply) {
        if (finished()) return;                 // Pedido já respondido: evita resposta duplicada ao EES.
        if (failed) return finish(ResponseCode::FAILURE, {});

        replies[camera_index] = reply;
        outstanding--;
        if (outstanding == 0) finish(ResponseCode::SUCCESS, std::move(replies));
    }
};

// ISS: requisição encaminhada ao gateway, aguardando o resultado das câmeras.
struct PendingGatewayCall {
    Address ees_address;                        // Remetente, para onde a resposta volta.
    EventId timeout;                            // Prazo de resposta do gateway.
};


// Parâmetros de uma câmera (linha de cameras.csv).
struct CameraConfig {
    int scenario_index;             // Cenário da linha
    std::string camera_id;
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
    double gateway_timeout;         // Prazo do ISS para a resposta do gateway (s); só nos cenários com gateway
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
