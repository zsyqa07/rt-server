#include "protocol/dispatcher.h"

#include <utility>

namespace rts {

void Dispatcher::registerHandler(Cmd cmd, Handler handler) {
    handlers_[static_cast<uint16_t>(cmd)] = std::move(handler);
}

bool Dispatcher::dispatch(ITransport::ConnId id, const Message& msg) const {
    const auto it = handlers_.find(static_cast<uint16_t>(msg.cmd));
    if (it == handlers_.end()) {
        return false;
    }
    it->second(id, msg);
    return true;
}

}   //namespace rts