#ifndef CIOTS_PROTOCOL_H
#define CIOTS_PROTOCOL_H

// Codec das mensagens do experimento.
//
//   EES -> ISS   REQ;<request_id>
//   ISS -> CS    REQ;<request_id>
//   CS  -> ISS   RES;<request_id>;<success>;<image_id>;<timestamp>;<location>
//   ISS -> EES   RES;<request_id>;<success>;<location>;<degraded_result>
//   ISS -> GW    REQ;<request_id>
//   GW  -> ISS   SET;<request_id>;<success>;<degraded>;<n>;<location_0>;...;<location_n-1>

#include "ns3/packet.h"
#include "ns3/ptr.h"

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>

namespace ns3 {
namespace proto {

static const char  FIELD_SEP = ';';
static const char* TAG_REQ   = "REQ";
static const char* TAG_RES   = "RES";
static const char* TAG_SET   = "SET";

static const size_t REQ_FIELDS = 2;
static const size_t RES_FIELDS = 5;          // ISS -> EES.
static const size_t CAMERA_RES_FIELDS = 6;   // CS -> ISS não carrega degraded_result.

// Casas decimais nos campos de tempo. O default do ostream (6 digitos
// SIGNIFICATIVOS) truncaria 47.251234 para 47.2512.
static const int TIME_PRECISION = 9;

inline std::string from_packet(Ptr<Packet> packet) {
    std::vector<uint8_t> buffer(packet->GetSize());
    packet->CopyData(buffer.data(), static_cast<uint32_t>(buffer.size()));
    return std::string(buffer.begin(), buffer.end());
}

inline Ptr<Packet> to_packet(const std::string& payload) {
    return Create<Packet>(reinterpret_cast<const uint8_t*>(payload.data()),
                          static_cast<uint32_t>(payload.size()));
}

// NAO usar std::getline/stringstream: ele descarta o campo vazio final,
// entao "RES;9;0;;;" seria lido com 5 campos em vez de 6.
inline std::vector<std::string> split(const std::string& payload) {
    std::vector<std::string> fields;
    size_t start = 0;
    while (true) {
        size_t pos = payload.find(FIELD_SEP, start);
        if (pos == std::string::npos) {
            fields.push_back(payload.substr(start));
            break;
        }
        fields.push_back(payload.substr(start, pos - start));
        start = pos + 1;
    }
    return fields;
}

// Conversoes sem excecao. Negativos sao rejeitados: nao existe id nem
// contagem de cameras negativa, e aceita-los mascara corrupcao no fio.
inline bool to_uint(const std::string& text, int& out) {
    std::istringstream in(text);
    int value = 0;
    in >> value;
    if (in.fail() || !in.eof() || value < 0) return false;
    out = value;
    return true;
}

inline bool to_double(const std::string& text, double& out) {
    std::istringstream in(text);
    double value = 0.0;
    in >> value;
    if (in.fail() || !in.eof()) return false;
    out = value;
    return true;
}

inline bool to_bool(const std::string& text, bool& out) {
    if (text == "1") { out = true;  return true; }
    if (text == "0") { out = false; return true; }
    return false;
}

inline std::string sanitize(const std::string& text) {
    std::string copy = text;
    for (size_t i = 0; i < copy.size(); ++i)
        if (copy[i] == FIELD_SEP) copy[i] = '_';
    return copy;
}

inline std::string format_time(double seconds) {
    std::ostringstream out;
    out << std::setprecision(TIME_PRECISION) << seconds;
    return out.str();
}

// --- REQ (EES -> ISS e ISS -> CS) -------------------------------------------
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
// success = 0: o ISS nao reuniu dado suficiente (recusa ou timeout das cameras).
struct LocationResult {
    int         request_id;         // eco do id da requisicao do EES
    bool        success;
    std::string location;           // onde o morador foi visto; vazio se !success
    bool        degraded_result;    // alguma resposta de camera veio do fallback

    LocationResult()
        : request_id(0), success(false), degraded_result(false) {}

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

// --- SET (Gateway -> ISS) --------------------------------------------------
// Resultado do ciclo de câmeras executado pelo CB no gateway: status do ciclo e o
// cômodo informado por cada câmera (vazio se a câmera não respondeu).
struct GatewayReply {
    int                      request_id;  // Id da requisição do ISS.
    bool                     success;     // Todas as câmeras responderam com sucesso.
    bool                     degraded;    // Resposta produzida pelo fallback (circuito aberto).
    std::vector<std::string> locations;   // Cômodo de cada câmera; vazio se o ciclo abortou.

    GatewayReply() : request_id(0), success(false), degraded(false) {}

    std::string serialize() const {
        std::ostringstream out;
        out << TAG_SET
            << FIELD_SEP << request_id
            << FIELD_SEP << (success ? 1 : 0)
            << FIELD_SEP << (degraded ? 1 : 0)
            << FIELD_SEP << locations.size();
        for (const std::string& location : locations) out << FIELD_SEP << sanitize(location);
        return out.str();
    }

    static bool parse(const std::string& payload, GatewayReply& out) {
        std::vector<std::string> f = split(payload);
        if (f.size() < 5 || f[0] != TAG_SET)        return false;
        if (!to_uint(f[1], out.request_id))         return false;
        if (!to_bool(f[2], out.success))            return false;
        if (!to_bool(f[3], out.degraded))           return false;
        int count = 0;
        if (!to_uint(f[4], count))                  return false;
        if (f.size() != 5 + static_cast<size_t>(count)) return false;
        out.locations.assign(f.begin() + 5, f.end());
        return true;
    }
};

} // namespace proto
} // namespace ns3

#endif // CIOTS_PROTOCOL_H