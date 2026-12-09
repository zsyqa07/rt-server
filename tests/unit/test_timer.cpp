#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "net/eventloop.h"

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
    std::vector<int> order;

    // 乱序注册，验证按到期时间执行，而不是按注册顺序
    loop.runAfter(30, [&] { order.push_back(1); });
    loop.runAfter(10, [&] { order.push_back(2); });
    loop.runAfter(20, [&] { order.push_back(3); });

    // 重复定时器：每 10ms 一次，第 3 次时退出
    int ticks = 0;
    
    loop.runRepeating(10, [&] {
        ++ticks;
        if (ticks == 3) loop.quit();
    });

    bool zeroFired = false;
    loop.runAfter(0, [&] {zeroFired = true; });
    loop.loop();
    CHECK(zeroFired);


    CHECK(order.size() == 3);
    CHECK(order[0] == 2);   // 10ms
    CHECK(order[1] == 3);   // 20ms
    CHECK(order[2] == 1);   // 30ms
    CHECK(ticks == 3);
    std::puts("timer OK");
    return 0;
}