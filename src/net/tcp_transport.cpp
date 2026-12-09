#include "net/tcp_transport.h"

#include <arpa/inet.h>

#include "net/acceptor.h"
#include "net/eventloop.h"
#include "net/tcp_connection.h"

#include "base/timestamp.h"

#include <algorithm>
#include <vector>

namespace rts {

TcpTransport::TcpTransport(EventLoop* loop) : loop_(loop) {}

TcpTransport::~TcpTransport() = default;

bool TcpTransport::listen(uint16_t port) {
    acceptor_ = std::make_unique<Acceptor>(loop_, port);
    acceptor_->setNewConnectionCallback([this](int fd) { onAccept(fd); });
    return true;
}

uint16_t TcpTransport::port() const {
    return acceptor_ ? acceptor_->port() : 0;
}

void TcpTransport::setCallbacks(Callbacks cb) {
    callbacks_ = std::move(cb);
}

void TcpTransport::onAccept(int fd) {
    const ConnId id = nextId_++;      // 先分配 id，再构造连接
    auto conn = std::make_shared<TcpConnection>(loop_, fd, id);

    conn->setMessageCallback(
        [this](const TcpConnectionPtr& c, const uint8_t* d, size_t n) {
            onFrame(c, d, n);
        });
    conn->setCloseCallback(
        [this](const TcpConnectionPtr& c) { onPeerClosed(c); });

    conns_.emplace(id, conn);
    conn->connectEstablished();

    if (callbacks_.onConnected) {
        callbacks_.onConnected(id);
    }
}

void TcpTransport::onFrame(const TcpConnectionPtr& conn, const uint8_t* data, size_t len) {
    if (callbacks_.onMessage) {
        callbacks_.onMessage(conn->id(), data, len);
    }
}

void TcpTransport::onPeerClosed(const TcpConnectionPtr& conn) {
    const ConnId id = conn->id();
    conns_.erase(id);
    // 调用方（TcpConnection::handleClose）持有 shared_ptr，
    // 所以这里 erase 不会让 conn 立刻销毁，可以安全继续使用 id
    if (callbacks_.onClosed) {
        callbacks_.onClosed(id);
    }
}

bool TcpTransport::send(ConnId id, const void* data, size_t len) {
    const auto it = conns_.find(id);
    if (it == conns_.end()) return false;

    // 分帧：4 字节大端长度 + 消息体
    const uint32_t netLen = htonl(static_cast<uint32_t>(len));
    it->second->send(&netLen, sizeof netLen);
    it->second->send(data, len);
    return true;
}

void TcpTransport::close(ConnId id) {
    const auto it = conns_.find(id);
    if (it == conns_.end()) return;
    it->second->shutdown();   // 异步：之后仍会收到 onClosed
}


void TcpTransport::setIdleTimeout(int64_t ms) {
    idleTimeoutMs_ = ms;
    if (heartbeatTimerId_ != 0) {
        loop_->cancelTimer(heartbeatTimerId_);
        heartbeatTimerId_ = 0;
    }
    if (ms <= 0) return;

    //扫描频率=超时的1/3，保证误差不超过超时的1/3
    const int64_t interval = std::max<int64_t>(50, ms / 3);
    heartbeatTimerId_ = loop_->runRepeating(static_cast<int>(interval), [this] { checkIdle(); });
}

void TcpTransport::checkIdle() {
    if (idleTimeoutMs_ <= 0) return;

    const int64_t now = nowMicros();
    const int64_t limit = idleTimeoutMs_ * 1000;

    //先收集，再关闭：forceClose会触发回调，回调里会erase conn_
    //边遍历边改容器是未定义行为
    std::vector<ConnId> stale;
    stale.reserve(8);
    for (const auto& kv : conns_) {
        if(now - kv.second->lastActive() > limit) {
            stale.push_back(kv.first);
        }
    }
    for (const ConnId id : stale) {
        const auto it = conns_.find(id);
        if (it != conns_.end()) {
            it->second->forceClose();
        }
    }
}

} // namespace rts