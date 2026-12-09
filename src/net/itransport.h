#pragma once

#include <cstdint>
#include <cstddef>
#include <functional>

namespace rts {

// 传输层契约：把一段【有边界的消息】可靠送到对端。
// 不保证送达时间；不保证对方业务已处理。
class ITransport {
public:
    using ConnId = uint64_t;

    struct Callbacks {
        // 连接建立。ConnId 单调递增，永不复用。
        std::function<void(ConnId)> onConnected;

        // 收到一条完整消息。
        // 注意：data 只在本次回调内有效，跨回调/跨线程使用必须自行拷贝。
        std::function<void(ConnId, const uint8_t* data, size_t len)> onMessage;

        // 连接关闭（对端关闭、出错、或本地 close）。
        std::function<void(ConnId)> onClosed;
    };

    virtual ~ITransport() = default;

    virtual bool listen(uint16_t port) = 0;
    virtual uint16_t port() const = 0;

    // 异步：数据进入该连接的输出缓冲区后立即返回。
    // 返回 true 只代表"已入队"，不代表对端已收到。
    virtual bool send(ConnId id, const void* data, size_t len) = 0;

    virtual void close(ConnId id) = 0;

    virtual void setCallbacks(Callbacks cb) = 0;
};

} // namespace rts