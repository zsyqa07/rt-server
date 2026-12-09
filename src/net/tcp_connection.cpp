#include "net/tcp_connection.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "net/channel.h"
#include "net/eventloop.h"
#include "base/timestamp.h"

namespace rts {

namespace {
constexpr size_t kMaxOutputBuffer = 16u << 20;  // 16MB 背压上限
}  // namespace

TcpConnection::TcpConnection(EventLoop* loop, int fd, ConnId id)
    : loop_(loop),
      fd_(fd),
      id_(id),
      channel_(std::make_unique<Channel>(loop, fd)),
      state_(State::kConnecting),
      lastActiveMicros_(nowMicros()),
      writing_(false) {
    channel_->setReadCallback([this] { handleRead(); });
    channel_->setWriteCallback([this] { handleWrite(); });
    channel_->setErrorCallback([this] { handleError(); });
    channel_->setCloseCallback([this] { handleClose(); });

    
}

TcpConnection::~TcpConnection() {
    // 顺序：先由 ~Channel 从 epoll 摘除，再关闭 fd。
    // 反过来的话，removeChannel 会对着已关闭的 fd 调 epoll_ctl，得到 EBADF。
    channel_.reset();
    ::close(fd_);
}

void TcpConnection::connectEstablished() {
    if (state_ != State::kConnecting) return;
    state_ = State::kConnected;
    channel_->enableReading();
}

// ---------------- 发送 ----------------

void TcpConnection::send(const void* data, size_t len) {
    if (loop_->isInLoop()) {
        sendInLoop(data, len);
    } else {
        // 跨线程：拷贝一份数据，切回 loop 线程再发
        std::string copy(static_cast<const char*>(data), len);
        Ptr self = shared_from_this();
        loop_->queueInLoop([self, copy = std::move(copy)] {
            self->sendInLoop(copy.data(), copy.size());
        });
    }
}

void TcpConnection::sendInLoop(const void* data, size_t len) {
    if (state_ == State::kDisconnected) return;
    lastActiveMicros_ = nowMicros();

    ssize_t nwrote = 0;
    size_t remaining = len;

    // 输出缓冲为空且没有在等可写：直接尝试写，省一次拷贝
    if (!writing_ && outputBuffer_.readableBytes() == 0) {
        nwrote = ::send(fd_, data, len, MSG_NOSIGNAL);  // 屏蔽 SIGPIPE
        if (nwrote >= 0) {
            remaining = len - static_cast<size_t>(nwrote);
        } else {
            nwrote = 0;
            if (errno != EAGAIN && errno != EWOULDBLOCK) {
                handleError();
                return;
            }
        }
    }

    if (remaining > 0) {
        if (outputBuffer_.readableBytes() + remaining > kMaxOutputBuffer) {
            forceCloseInLoop();   // 对端不读，保护自己的内存
            return;
        }
        outputBuffer_.append(static_cast<const char*>(data) + nwrote, remaining);
        if (!writing_) {
            writing_ = true;
            channel_->enableWriting();
        }
    }
}

void TcpConnection::handleWrite() {
    if (!writing_) return;

    const ssize_t n = ::write(fd_, outputBuffer_.peek(), outputBuffer_.readableBytes());
    if (n > 0) {
        outputBuffer_.retrieve(static_cast<size_t>(n));
        if (outputBuffer_.readableBytes() == 0) {
            writing_ = false;
            channel_->disableWriting();
            if (state_ == State::kDisconnecting) {
                shutdownInLoop();
            }
        }
    } else if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) {
        handleError();
    }
}

// ---------------- 接收与分帧 ----------------

void TcpConnection::handleRead() {
    int savedErrno = 0;
    const size_t n = inputBuffer_.readFd(fd_, &savedErrno);

    if (n == 0) {
        if (savedErrno == 0) {                       // 对端关闭
            handleClose();
        } else if (savedErrno == EAGAIN || savedErrno == EWOULDBLOCK ||
                   savedErrno == EINTR) {            // ET 模式的正常出口
            return;
        } else {
            handleError();
        }
        return;
    }

    lastActiveMicros_ = nowMicros();

    // 循环拆包：可能一次读到多帧，也可能只有半帧
    for (;;) {
        if (inputBuffer_.readableBytes() < 4) break;

        uint32_t len = 0;
        std::memcpy(&len, inputBuffer_.peek(), 4);
        len = ntohl(len);

        if (len == 0 || len > kMaxFrameSize) {
            forceCloseInLoop();      // 非法长度头
            return;
        }
        if (inputBuffer_.readableBytes() < 4 + len) break;   // 半包，等下次

        inputBuffer_.retrieve(4);
        const auto* body = reinterpret_cast<const uint8_t*>(inputBuffer_.peek());

        Ptr self = shared_from_this();   // 保命：回调里可能把自己删掉
        if (messageCallback_) {
            messageCallback_(self, body, len);
        }
        if (state_ == State::kDisconnected) return;   // 回调里关闭了

        inputBuffer_.retrieve(len);
    }
}

// ---------------- 关闭 ----------------

void TcpConnection::shutdown() {
    if (state_ != State::kConnected) return;
    state_ = State::kDisconnecting;
    if (!writing_) {
        shutdownInLoop();
    }
    // 还有数据没发完：等 handleWrite 发完再走 shutdownInLoop
}

void TcpConnection::shutdownInLoop() {
    channel_->disableAll();
    ::shutdown(fd_, SHUT_WR);
    // 不 close：等对端读完并关闭，read 返回 0 时再由 handleClose 收尾
}

void TcpConnection::forceClose() {
    if (state_ == State::kDisconnected) return;
    forceCloseInLoop();
}

void TcpConnection::forceCloseInLoop() {
    if (state_ == State::kDisconnected) return;
    handleClose();
}

void TcpConnection::handleClose() {
    if (state_ == State::kDisconnected) return;
    state_ = State::kDisconnected;
    channel_->disableAll();

    Ptr self = shared_from_this();
    if (closeCallback_) {
        closeCallback_(self);   // transport 在这里从 map 中移除，引用计数最后 -1
    }
}

void TcpConnection::handleError() {
    handleClose();
}

} // namespace rts