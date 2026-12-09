#include <csignal>
#include <cstdio>
#include <deque>
#include <memory>
#include <string>
#include <utility>

#include "core/world.h"
#include "game/room.h"
#include "net/eventloop.h"
#include "net/tcp_transport.h"
#include "protocol/codec.h"
#include "protocol/dispatcher.h"
#include "protocol/message.h"

namespace {

void sendMessage(rts::ITransport& transport, rts::ITransport::ConnId id,
                 rts::Cmd cmd, uint32_t seq, const std::string& payload) {
    rts::Message msg;
    msg.cmd = cmd;
    msg.seq = seq;
    msg.payload = payload;

    std::string buf;
    rts::Codec::encode(msg, &buf);
    transport.send(id, buf.data(), buf.size());
}

// kInput 负载：op(1) + dir(1)
bool decodeInput(const std::string& p, rts::core::Input* out) {
    if (p.size() < 2) return false;
    const auto op = static_cast<uint8_t>(static_cast<unsigned char>(p[0]));
    if (op < 1 || op > 3) return false;
    out->op  = static_cast<rts::core::Op>(op);
    out->dir = static_cast<int8_t>(p[1]);
    return true;
}

}  // namespace

int main() {
    std::signal(SIGPIPE, SIG_IGN);
    std::setvbuf(stdout, nullptr, _IOLBF, 0);

    rts::EventLoop loop;
    rts::TcpTransport transport(&loop);
    transport.setIdleTimeout(30000);

    rts::Dispatcher dispatcher;

    std::deque<std::pair<rts::ITransport::ConnId, uint32_t>> waiting;
    std::unique_ptr<rts::Room> room;

    // ---------------- 进房间 ----------------
    dispatcher.registerHandler(
        rts::Cmd::kEnterRoom,
        [&](rts::ITransport::ConnId id, const rts::Message& msg) {
            if (room) {
                sendMessage(transport, id, rts::Cmd::kEnterResp, msg.seq, "busy");
                return;
            }
            waiting.emplace_back(id, msg.seq);

            if (waiting.size() < 2) {
                sendMessage(transport, id, rts::Cmd::kEnterResp, msg.seq, "waiting");
                return;
            }

            auto [a, seqA] = waiting[0];
            auto [b, seqB] = waiting[1];
            waiting.clear();

            room = std::make_unique<rts::Room>(
                &loop,
                [&transport](rts::ITransport::ConnId cid, const void* d, size_t n) {
                    sendMessage(transport, cid, rts::Cmd::kFrame, 0,
                                std::string(static_cast<const char*>(d), n));
                },
                a, b);

            room->setFinishCallback([&loop, &room] {
                // 延迟销毁：finish 可能发生在 tick() 内部，
                // 那时 Room 还在调用栈上，直接 reset 会崩
                loop.queueInLoop([&room] { room.reset(); });
            });

            room->start();

            sendMessage(transport, a, rts::Cmd::kEnterResp, seqA, "match");
            sendMessage(transport, b, rts::Cmd::kEnterResp, seqB, "match");
            std::printf("room started: %llu vs %llu\n",
                        static_cast<unsigned long long>(a),
                        static_cast<unsigned long long>(b));
        });

    // ---------------- 操作输入 ----------------
    dispatcher.registerHandler(
        rts::Cmd::kInput,
        [&](rts::ITransport::ConnId id, const rts::Message& msg) {
            if (!room) return;
            rts::core::Input in;
            if (!decodeInput(msg.payload, &in)) return;
            room->onInput(id, in);
        });

    // ---------------- 心跳 ----------------
    dispatcher.registerHandler(
        rts::Cmd::kPing,
        [&](rts::ITransport::ConnId id, const rts::Message& msg) {
            sendMessage(transport, id, rts::Cmd::kPong, msg.seq, "");
        });

    // ---------------- 传输层回调 ----------------
    rts::ITransport::Callbacks cb;

    cb.onConnected = [](rts::ITransport::ConnId id) {
        std::printf("[%llu] connected\n", static_cast<unsigned long long>(id));
    };

    cb.onMessage = [&transport, &dispatcher](rts::ITransport::ConnId id,
                                             const uint8_t* data, size_t len) {
        rts::Message msg;
        if (!rts::Codec::decode(data, len, &msg)) {
            transport.close(id);
            return;
        }
        if (!dispatcher.dispatch(id, msg)) {
            std::printf("[%llu] unknown cmd=%u\n",
                        static_cast<unsigned long long>(id),
                        static_cast<unsigned>(msg.cmd));
        }
    };

    cb.onClosed = [&](rts::ITransport::ConnId id) {
        std::printf("[%llu] closed\n", static_cast<unsigned long long>(id));
        if (room) room->onLeave(id);
    };

    transport.setCallbacks(std::move(cb));

    if (!transport.listen(0)) {
        std::fprintf(stderr, "listen failed\n");
        return 1;
    }
    std::printf("listening on %u\n", static_cast<unsigned>(transport.port()));

    loop.loop();
    return 0;
}