#ifndef SIMULATION_PROTOCOL_H
#define SIMULATION_PROTOCOL_H

// Codec das mensagens do experimento (as structs das mensagens ficam em types.h).
//
//   EES -> ISS   REQ;<request_id>
//   ISS -> CS    REQ;<request_id>
//   CS  -> ISS   RES;<request_id>;<success>;<image_id>;<timestamp>
//   ISS -> EES   RES;<request_id>;<code>
//   ISS -> GW    REQ;<request_id>
//   GW  -> ISS   SET;<request_id>;<code>;<n>;<camera_0>;...;<camera_n-1>
//                (camera_i = <request_id>;<success>;<image_id>;<timestamp>, o CameraReply sem a tag)
//
//   <code> = ResponseCode: 0 = sucesso, 1 = falha (inclui fail-fast do CB), 2 = degradada (mascaramento do CB).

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
static const size_t RES_FIELDS = 3;          // ISS -> EES.
static const size_t CAMERA_RES_FIELDS = 5;   // CS -> ISS.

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

} // namespace proto
} // namespace ns3

#endif // SIMULATION_PROTOCOL_H