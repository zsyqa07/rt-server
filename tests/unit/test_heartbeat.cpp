#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <thread>

#include "net/eventloop.h"
#include "net/tcp_transport.h"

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
    rts::TcpTransport server(&loop);
    server.setIdleTimeout(300);      // 300ms 无读写就踢

    std::atomic<int> connected{0};
    std::atomic<int> closed{0};

    rts::ITransport::Callbacks cb;
    cb.onConnected = [&](rts::ITransport::ConnId) { ++connected; };
    cb.onClosed = [&](rts::ITransport::ConnId) { ++closed; };
    server.setCallbacks(std::move(cb));

    CHECK(server.listen(0));
    const uint16_t port = server.port();

    std::thread client([&] {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
            ::close(fd);
            return;
        }
        // 连上后什么都不发，等被踢
        std::this_thread::sleep_for(std::chrono::milliseconds(1000));

        char c = 0;
        const ssize_t n = ::read(fd, &c, 1);   // 应该读到 EOF（0）
        if (n == 0) std::puts("client saw EOF");
        ::close(fd);
        loop.quit();
    });

    loop.loop();
    client.join();

    CHECK(connected.load() == 1);
    CHECK(closed.load() == 1);
    std::puts("heartbeat OK");
    return 0;
}