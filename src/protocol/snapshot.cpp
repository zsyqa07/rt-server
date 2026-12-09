#include "protocol/snapshot.h"

#include <arpa/inet.h>

#include <cstring>

namespace rts {

namespace {
constexpr size_t kPlayerBytes = 4 + 2 + 2 + 2 + 2;   // 12
constexpr size_t kFixedBytes  = 4 + 1;               // frame + count
}  // namespace

void encodeSnapshot(const core::World& w, std::string* out) {
    out->clear();
    out->resize(kFixedBytes + kPlayerBytes * 2);

    char* p = out->data();

    const uint32_t netFrame = htonl(w.frame);
    std::memcpy(p, &netFrame, 4);
    p += 4;

    *p++ = 2;   // player count

    for (const auto& pl : w.players) {
        const uint32_t id = htonl(pl.id);
        const uint16_t x  = htons(static_cast<uint16_t>(pl.x));
        const uint16_t y  = htons(static_cast<uint16_t>(pl.y));
        const uint16_t hp = htons(static_cast<uint16_t>(pl.hp));
        const uint16_t cd = htons(pl.cd);

        std::memcpy(p, &id, 4); p += 4;
        std::memcpy(p, &x, 2);  p += 2;
        std::memcpy(p, &y, 2);  p += 2;
        std::memcpy(p, &hp, 2); p += 2;
        std::memcpy(p, &cd, 2); p += 2;
    }
}

bool decodeSnapshot(const uint8_t* data, size_t len, core::World* out) {
    if (len < kFixedBytes) return false;

    uint32_t netFrame = 0;
    std::memcpy(&netFrame, data, 4);
    out->frame = ntohl(netFrame);

    const uint8_t count = data[4];
    if (count != 2) return false;
    if (len < kFixedBytes + kPlayerBytes * count) return false;

    const uint8_t* p = data + kFixedBytes;
    for (int i = 0; i < 2; ++i) {
        uint32_t id = 0;
        uint16_t x = 0, y = 0, hp = 0, cd = 0;
        std::memcpy(&id, p, 4); p += 4;
        std::memcpy(&x, p, 2);  p += 2;
        std::memcpy(&y, p, 2);  p += 2;
        std::memcpy(&hp, p, 2); p += 2;
        std::memcpy(&cd, p, 2); p += 2;

        out->players[i].id = ntohl(id);
        out->players[i].x  = static_cast<int16_t>(ntohs(x));
        out->players[i].y  = static_cast<int16_t>(ntohs(y));
        out->players[i].hp = static_cast<int16_t>(ntohs(hp));
        out->players[i].cd = ntohs(cd);
    }
    return true;
}

} // namespace rts