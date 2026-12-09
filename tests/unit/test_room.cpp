#include <cstdio>
#include <string>
#include <vector>

#include "core/world.h"
#include "game/room.h"
#include "net/eventloop.h"
#include "protocol/snapshot.h"

#define CHECK(cond)                                  \
    do {                                             \
        if (!(cond)) {                               \
            std::fprintf(stderr, "FAIL %d: %s\n",    \
                         __LINE__, #cond);           \
            return 1;                                \
        }                                            \
    } while (0)

int main() {
    rts::EventLoop loop;
    std::vector<std::string> snaps;

    {
        rts::Room room(&loop,
                       [&](rts::ITransport::ConnId, const void* d, size_t n) {
                           snaps.emplace_back(static_cast<const char*>(d), n);
                       },
                       1, 2);
        room.start();

        // 第 100ms 发一次"向上"
        loop.runAfter(100, [&] { room.onInput(1, rts::core::Input{rts::core::Op::kMove, 0}); });
        loop.runAfter(300, [&] { loop.quit(); });

        loop.loop();
    }

    // 300ms / 50ms ≈ 6 帧，每帧 2 个接收者 → 至少 10 条
    CHECK(snaps.size() >= 10);

    rts::core::World w;
    CHECK(rts::decodeSnapshot(
        reinterpret_cast<const uint8_t*>(snaps.back().data()), snaps.back().size(), &w));

    CHECK(w.frame >= 5);
    // 玩家 1 从 (4,4) 向上走了一格
    CHECK(w.players[0].x == 4);
    CHECK(w.players[0].y == 3);

    std::puts("room OK");
    return 0;
}