#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <unordered_map>

#include "net/itransport.h"

namespace rts {

class Acceptor;
class EventLoop;
class TcpConnection;

// ITransport 的 TCP 实现：负责连接管理 + 消息分帧（4 字节长度前缀）。
class TcpTransport : public ITransport {
public:
    explicit TcpTransport(EventLoop* loop);
    ~TcpTransport() override;

    bool     listen(uint16_t port) override;
    uint16_t port() const override;
    bool     send(ConnId id, const void* data, size_t len) override;
    void     close(ConnId id) override;
    void     setCallbacks(Callbacks cb) override;

    //超过ms毫秒没有任何读写就断开，0=关闭心跳
    void setIdleTimeout(int64_t ms);

    size_t connectionCount() const { return conns_.size(); }

private:
    using TcpConnectionPtr = std::shared_ptr<TcpConnection>;

    void onAccept(int fd);
    void onFrame(const TcpConnectionPtr& conn, const uint8_t* data, size_t len);
    void onPeerClosed(const TcpConnectionPtr& conn);

    void checkIdle();

    int64_t  idleTimeoutMs_ = 0;
    uint64_t heartbeatTimerId_ = 0;

    EventLoop*  loop_;
    std::unique_ptr<Acceptor> acceptor_;
    Callbacks   callbacks_;

    std::unordered_map<ConnId, TcpConnectionPtr> conns_;
    ConnId nextId_ = 1;   // 单调递增，永不复用
};

} // namespace rts