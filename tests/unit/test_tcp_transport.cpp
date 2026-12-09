#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>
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

static void writeAll(int fd, const void* data, size_t len) {
    const char* p = static_cast<const char*>(data);
    size_t off = 0;
    while (off < len) {
        const ssize_t n = ::write(fd, p + off, len - off);
        if (n <= 0) return;
        off += static_cast<size_t>(n);
    }
}

static bool readN(int fd, void* buf, size_t n) {
    auto* p = static_cast<char*>(buf);
    size_t got = 0;
    while (got < n) {
        const ssize_t r = ::read(fd, p + got, n - got);
        if (r <= 0) return false;
        got += static_cast<size_t>(r);
    }
    return true;
}

int main() {
    rts::EventLoop loop;
    rts::TcpTransport server(&loop);
    CHECK(server.listen(0));
    const uint16_t port = server.port();
    CHECK(port != 0);

    std::atomic<int> connected{0};
    std::atomic<int> closed{0};

    rts::ITransport::Callbacks cb;
    cb.onConnected = [&](rts::ITransport::ConnId) { ++connected; };
    cb.onMessage = [&](rts::ITransport::ConnId id, const uint8_t* d, size_t n) {
        server.send(id, d, n);          // echo
    };
    cb.onClosed = [&](rts::ITransport::ConnId) { ++closed; };
    server.setCallbacks(std::move(cb));

    std::string echoed;
    std::thread client([&] {
        const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) return;

        sockaddr_in addr{};
        addr.sin_family = AF_INET;
        addr.sin_port = htons(port);
        addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
        if (::connect(fd, reinterpret_cast<sockaddr*>(&addr), sizeof addr) != 0) {
            std::fprintf(stderr, "connect failed\n");
            ::close(fd);
            return;
        }

        const std::string body = "ping";
        const uint32_t netLen = htonl(static_cast<uint32_t>(body.size()));
        writeAll(fd, &netLen, 4);
        writeAll(fd, body.data(), body.size());

        uint32_t rl = 0;
        if (!readN(fd, &rl, 4)) { ::close(fd); return; }
        rl = ntohl(rl);
        echoed.resize(rl);
        readN(fd, echoed.data(), rl);

        ::close(fd);
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
        loop.quit();
    });

    loop.loop();
    client.join();

    CHECK(echoed == "ping");
    CHECK(connected.load() == 1);
    CHECK(closed.load() == 1);
    std::puts("transport OK");
    return 0;
}