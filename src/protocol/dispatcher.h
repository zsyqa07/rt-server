#pragma once

#include <cstdint>
#include <functional>
#include <unordered_map>

#include "net/itransport.h"
#include "protocol/message.h"

namespace rts {

//cmd->处理函数的路由表
//网络层只管投递字节，谁处理哪种消息由这里决定
class Dispatcher {
public:
    using Handler = std::function<void(ITransport::ConnId, const Message&)>;

    void registerHandler(Cmd, Handler handler);

    //返回false表示这个cmd没有注册处理器
    bool dispatch(ITransport::ConnId id, const Message& msg) const;

private:
    std::unordered_map<uint16_t, Handler> handlers_;
};

}   //namespace rts
