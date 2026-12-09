#include <chrono>
#include <cstdio>
#include <thread>

#include "net/eventloop.h"

#define CHECK(cond)                                              \
    do {                                                         \
        if (!(cond)) {                                           \
            std::fprintf(stderr, "FAIL: %s\n", #cond);           \
            return 1;                                            \
        }                                                        \
    } while (0)

int main() {
    rts::EventLoop loop;
    int counter = 0;

    // 另一个线程投递任务，验证 runInLoop 能唤醒并执行
    std::thread worker([&loop, &counter] {
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        loop.runInLoop([&counter] { counter = 1; });
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        loop.quit();
    });

    loop.loop();
    worker.join();

    CHECK(counter == 1);
    std::puts("eventloop OK");
    return 0;
}