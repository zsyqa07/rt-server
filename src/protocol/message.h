#pragma once

#include <cstdint>
#include <string>

namespace rts {

//应用层消息类型，上行1~99，下行101起，便于抓包时区分方向
enum class Cmd : uint64_t {
    kLogin      = 1,    //上行：登录
    kEnterRoom  = 2,    //上行：进入房间
    kInput      = 3,    //上行：操作输入
    kPing       = 4,    //上行：心跳

    kLoginResp  = 101,  //下行：登录结果
    kEnterResp  = 102,  //下行：进房结果
    kFrame      = 103,  //下行：帧数据
    kPong       = 104,  //下行：心跳回应
};

constexpr size_t kHeaderSize = 2 + 4;   //cmd + seq

struct Message {
    Cmd         cmd = Cmd::kPing;
    uint32_t    seq = 0;
    std::string payload;
};

}   //namespace rts