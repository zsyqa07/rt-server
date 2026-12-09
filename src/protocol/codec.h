#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "protocol/message.h"

namespace rts {

//消息编解码，只管一条消息header+payload
//不负责分帧，分帧是传输层的事情
class Codec {
public:
    //编码到out，会先清空out
    static void encode(const Message& msg, std::string* out);

    //编码一条完整消息，长度不足返回false
    static bool decode(const uint8_t* data, size_t len, Message* out);
};

}   //namespace rts