#include "net/acceptor.h"

#include <unistd.h>

#include "net/eventloop.h"
#include "net/socket_util.h"

namespace rts {

Acceptor::Acceptor(EventLoop* loop, uint16_t port)
    :loop_(loop),
     listenFd_(net::createNonblockingSocket()),
     acceptChannel_(loop, listenFd_) {
    net::setReuseAddr(listenFd_);
    net::bindListen(listenFd_, port);

    acceptChannel_.setReadCallback([this] {handleRead(); });
    acceptChannel_.enableReading();
}

Acceptor::~Acceptor() {
    acceptChannel_.disableAll();  //先从epoll摘除
    ::close(listenFd_);
}

uint16_t Acceptor::port() const {
    return net::localPort(listenFd_);
}

void Acceptor::handleRead() {
    loop_->assertInLoop();
    //关键，ET模式下必须循环accept到EAGIN
    // 只 accept 一次的话，一次性涌入多个连接时，剩余连接不会再有通知
    for(;;) {
        const int fd = net::acceptNonblocking(listenFd_);
        if(fd < 0) {
            break;
        }
        if(cb_) {
            cb_(fd);
        } else {
            ::close(fd);
        }
    }
}

}   //namespace rts