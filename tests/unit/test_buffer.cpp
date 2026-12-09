#include <sys/socket.h>
#include <unistd.h>

#include <cstdio>
#include <cstring>
#include <string>

#include "net/buffer.h"

#define CHECK(cond)                                     \
    do {                                                \
        if (!(cond)) {                                  \
            std::fprintf(stderr, "FAIL %s:%d: %s\n",    \
                         __FILE__, __LINE__, #cond);    \
            return 1;                                   \
        }                                               \
    } while (0)

int main() {
    // 1. 基本 append / retrieve
    {
        rts::Buffer b;
        CHECK(b.readableBytes() == 0);
        b.append("hello", 5);
        CHECK(b.readableBytes() == 5);
        CHECK(std::strncmp(b.peek(), "hello", 5) == 0);
        b.retrieve(2);
        CHECK(b.readableBytes() == 3);
        CHECK(std::strncmp(b.peek(), "llo", 3) == 0);
        b.retrieveAll();
        CHECK(b.readableBytes() == 0);
    }

    // 2. 扩容：写超过初始容量
    {
        rts::Buffer b(16);
        std::string big(1000, 'x');
        b.append(big.data(), big.size());
        CHECK(b.readableBytes() == 1000);
        CHECK(std::strncmp(b.peek() + 999, "x", 1) == 0);
    }

    // 3. 反复写入 / 读取，验证不会无限增长
    {
        rts::Buffer b(64);
        for (int i = 0; i < 1000; ++i) {
            b.append("0123456789", 10);
            b.retrieve(10);
        }
        CHECK(b.readableBytes() == 0);
        CHECK(b.writableBytes() >= 64);
    }

    // 4. readFd：从 socketpair 读
    {
        int fds[2];
        CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
        const char* msg = "network-data";
        CHECK(::write(fds[1], msg, std::strlen(msg)) ==
              static_cast<ssize_t>(std::strlen(msg)));

        rts::Buffer b;
        int savedErrno = 0;
        const size_t n = b.readFd(fds[0], &savedErrno);
        CHECK(n == std::strlen(msg));
        CHECK(b.readableBytes() == std::strlen(msg));
        CHECK(std::strncmp(b.peek(), msg, n) == 0);

        ::close(fds[0]);
        ::close(fds[1]);
    }

    // 5. 大块数据 + readFd 跨扩容
    {
        int fds[2];
        CHECK(::socketpair(AF_UNIX, SOCK_STREAM, 0, fds) == 0);
        std::string big(200000, 'A');
        ssize_t off = 0;
        while (off < static_cast<ssize_t>(big.size())) {
            const ssize_t w = ::write(fds[1], big.data() + off, big.size() - off);
            CHECK(w > 0);
            off += w;
        }
        rts::Buffer b;
        int savedErrno = 0;
        size_t total = 0;
        while (total < big.size()) {
            const size_t n = b.readFd(fds[0], &savedErrno);
            CHECK(n > 0);
            total += n;
        }
        CHECK(b.readableBytes() == big.size());
        ::close(fds[0]);
        ::close(fds[1]);
    }

    std::puts("buffer OK");
    return 0;
}