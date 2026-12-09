#include <sys/socket.h>
#include <unistd.h>
#include <arpa/inet.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <memory>
#include <string>
#include <thread>
#include <vector>

#include "net/eventloop.h"
#include "net/tcp_connection.h"

#define CHECK(cond)                                  \
    do {                                             \
        if (!(cond)) {                               \
            std::fprintf(stderr, "FAIL %d: %s\n",    \
                         __LINE__, #cond);           \
            return 1;                                \
        }                                            \
    } while (0)

static void writeAll(int fd, const void* data, size_t len) {
    const char* p = static_cast<const char*>(data);
    size_t off = 0;
    while (off < len) {
        const ssize_t n = ::write(fd, p + off, len - off);
        if (n <= 0) return;
        off += static_cast<size_t>(n);
    }
}

static void sendFrame(int fd, const std::string& body) {
    const uint32_t netLen = htonl(static_cast<uint32_t>(body.size()));
    std::string pkt(reinterpret_cast<const char*>(&netLen), 4);
    pkt += body;
    ssize_t off = 0;
    while (off < static_cast<ssize_t>(pkt.size())) {
        const ssize_t n = ::write(fd, pkt.data() + off, pkt.size() - off);
        if (n <= 0) break;
        off += n;
    }
}

int main() {
    int fds[2];
    CHECK(::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, fds) == 0);

    rts::EventLoop loop;
    std::vector<std::string> received;
    auto conn = std::make_shared<rts::TcpConnection>(&loop, fds[0], 1);

    conn->setMessageCallback([&received](const rts::TcpConnection::Ptr&,
                                         const uint8_t* data, size_t len) {
        received.emplace_back(reinterpret_cast<const char*>(data), len);
    });
    conn->connectEstablished();

    std::thread peer([&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        sendFrame(fds[1], "first");            // 一帧
        sendFrame(fds[1], "second");           // 紧接着一帧（粘包）
        // 半包：先发长度 + 一半内容，稍后再发剩下的
        const std::string body = "third";
        const uint32_t netLen = htonl(static_cast<uint32_t>(body.size()));
        writeAll(fds[1], &netLen, 4);
        writeAll(fds[1], body.data(), 2);
        std::this_thread::sleep_for(std::chrono::milliseconds(30));
        writeAll(fds[1], body.data() + 2, body.size() - 2);

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        loop.quit();
    });

    loop.loop();
    peer.join();

    CHECK(received.size() == 3);
    CHECK(received[0] == "first");
    CHECK(received[1] == "second");
    CHECK(received[2] == "third");
    std::puts("tcp_connection OK");

    ::close(fds[0]);
    ::close(fds[1]);
    return 0;
}