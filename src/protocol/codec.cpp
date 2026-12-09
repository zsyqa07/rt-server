#include "protocol/codec.h"

#include <arpa/inet.h>

#include <cstring>

namespace rts {

void Codec::encode(const Message& msg, std::string* out) {
    out->clear();
    out->resize(kHeaderSize);

    const uint16_t netCmd = htons(static_cast<uint16_t>(msg.cmd));
    const uint32_t netSeq = htonl(msg.seq);

    std::memcpy(out->data(), &netCmd, sizeof netCmd);
    std::memcpy(out->data() + 2, &netSeq, sizeof netSeq);

    out->append(msg.payload);
}

bool Codec::decode(const uint8_t* data, size_t len, Message* out) {
    if (len < kHeaderSize) {
        return false;
    }

    uint16_t netCmd = 0;
    uint32_t netSeq = 0;
    std::memcpy(&netCmd, data, sizeof netCmd);
    std::memcpy(&netSeq, data + 2, sizeof netSeq);

    out->cmd = static_cast<Cmd>(ntohs(netCmd));
    out->seq = ntohl(netSeq);
    out->payload.assign(reinterpret_cast<const char*>(data + kHeaderSize), len - kHeaderSize);

    return true;
}

}