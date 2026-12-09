#include "game/room.h"

#include <string>

#include "net/eventloop.h"
#include "protocol/snapshot.h"

namespace rts {

Room::Room(EventLoop* loop, SendFn send,
           ITransport::ConnId a, ITransport::ConnId b)
    : loop_(loop), send_(std::move(send)), a_(a), b_(b) {
    core::worldInit(world_, a, b);
}

Room::~Room() {
    if (timerId_ != 0) {
        loop_->cancelTimer(timerId_);
    }
}

void Room::start() {
    const int intervalMs = 1000 / core::kTickHz;   // 50ms
    timerId_ = loop_->runRepeating(intervalMs, [this] { tick(); });
}

void Room::onInput(ITransport::ConnId id, const core::Input& in) {
    if (stopped_) return;
    if (id != a_ && id != b_) return;
    pending_[id] = in;      // 同一帧内多次输入，以最后一次为准
}

void Room::onLeave(ITransport::ConnId id) {
    if (id == a_ || id == b_) {
        stop();
    }
}

void Room::tick() {
    if (stopped_) return;

    for (const auto& kv : pending_) {
        core::applyInput(world_, kv.first, kv.second);
    }
    pending_.clear();

    core::advanceTick(world_);
    broadcastSnapshot();

    if (world_.finished) {
        stop();
    }
}

void Room::broadcastSnapshot() {
    std::string snap;
    encodeSnapshot(world_, &snap);

    send_(a_, snap.data(), snap.size());
    send_(b_, snap.data(), snap.size());
}

void Room::stop() {
    if (stopped_) return;
    stopped_ = true;
    // 注意：这里不 cancelTimer。
    // 如果 stop() 是从 tick() 里调的，取消自己所在的定时器在 TimerQueue 里是无效的
    // （该定时器已经从未触发列表中摘出，cancel 找不到它，之后还会被重新排入）。
    // 交给 ~Room() 取消即可，最多多发 0 帧。
    if (finishCb_) {
        finishCb_();
    }
}

} // namespace rts