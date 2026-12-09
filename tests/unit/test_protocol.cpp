#include <cstdio>
#include <string>

#include "protocol/codec.h"
#include "protocol/dispatcher.h"
#include "protocol/message.h"

#define CHECK(cond)                                  \
    do {                                             \
        if (!(cond)) {                               \
            std::fprintf(stderr, "FAIL %d: %s\n",    \
                         __LINE__, #cond);           \
            return 1;                                \
        }                                            \
    } while (0)

int main() {
    // 1. 编解码往返
    {
        rts::Message in;
        in.cmd = rts::Cmd::kInput;
        in.seq = 0x01020304;
        in.payload = "move:3,4";

        std::string buf;
        rts::Codec::encode(in, &buf);
        CHECK(buf.size() == rts::kHeaderSize + in.payload.size());

        rts::Message out;
        CHECK(rts::Codec::decode(
            reinterpret_cast<const uint8_t*>(buf.data()), buf.size(), &out));
        CHECK(out.cmd == in.cmd);
        CHECK(out.seq == in.seq);
        CHECK(out.payload == in.payload);
    }

    // 2. 空 payload
    {
        rts::Message in;
        in.cmd = rts::Cmd::kPing;
        in.seq = 7;
        std::string buf;
        rts::Codec::encode(in, &buf);
        CHECK(buf.size() == rts::kHeaderSize);

        rts::Message out;
        CHECK(rts::Codec::decode(
            reinterpret_cast<const uint8_t*>(buf.data()), buf.size(), &out));
        CHECK(out.payload.empty());
    }

    // 3. 长度不足必须拒绝，不能越界读
    {
        rts::Message out;
        const uint8_t junk[3] = {1, 2, 3};
        CHECK(!rts::Codec::decode(junk, sizeof junk, &out));
        CHECK(!rts::Codec::decode(nullptr, 0, &out));
    }

    // 4. 大 payload 不丢字节
    {
        rts::Message in;
        in.cmd = rts::Cmd::kFrame;
        in.seq = 99;
        in.payload.assign(1000, 'x');
        std::string buf;
        rts::Codec::encode(in, &buf);

        rts::Message out;
        CHECK(rts::Codec::decode(
            reinterpret_cast<const uint8_t*>(buf.data()), buf.size(), &out));
        CHECK(out.payload.size() == 1000);
        CHECK(out.payload == in.payload);
    }

    // 5. 分发路由
    {
        rts::Dispatcher d;
        int called = 0;
        rts::Cmd got = rts::Cmd::kPing;
        rts::ITransport::ConnId gotId = 0;

        d.registerHandler(rts::Cmd::kLogin,
                          [&](rts::ITransport::ConnId id, const rts::Message& m) {
                              ++called;
                              gotId = id;
                              got = m.cmd;
                          });

        rts::Message msg;
        msg.cmd = rts::Cmd::kLogin;
        CHECK(d.dispatch(42, msg));
        CHECK(called == 1);
        CHECK(gotId == 42);
        CHECK(got == rts::Cmd::kLogin);

        // 未注册的 cmd
        rts::Message unknown;
        unknown.cmd = rts::Cmd::kFrame;
        CHECK(!d.dispatch(42, unknown));
        CHECK(called == 1);
    }

    std::puts("protocol OK");
    return 0;
}