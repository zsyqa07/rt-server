#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <unordered_map>

#include "core/world.h"
#include "net/itransport.h"

namespace rts {

class EventLoop;

// 一个 1v1 房间：驱动 20Hz 帧循环，收集输入，广播快照。
class Room {
public:
    using SendFn = std::function<void(ITransport::ConnId, const void* data, size_t len)>;
    
    using FinishCallback = std::function<void()>;

    Room(EventLoop* loop, SendFn send,
         ITransport::ConnId a, ITransport::ConnId b);
    ~Room();

    Room(const Room&) = delete;
    Room& operator=(const Room&) = delete;

    void start();

    // 收下输入，不立刻执行：等下一帧统一处理（这就是"帧同步"的基本形态）
    void onInput(ITransport::ConnId id, const core::Input& in);

    // 有人离开：房间直接结束
    void onLeave(ITransport::ConnId id);

    bool     finished() const { return stopped_; }
    uint32_t frame() const    { return world_.frame; }

    void setFinishCallback(FinishCallback cb) { finishCb_ = std::move(cb); };

private:
    void tick();
    void stop();
    void broadcastSnapshot();

    EventLoop*  loop_;
    SendFn      send_;
    ITransport::ConnId a_;
    ITransport::ConnId b_;

    FinishCallback finishCb_;

    core::World world_;
    std::unordered_map<ITransport::ConnId, core::Input> pending_;

    uint64_t timerId_ = 0;
    bool     stopped_ = false;
};

} // namespace rts