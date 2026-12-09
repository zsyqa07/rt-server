#pragma once

#include<functional>

namespace rts {

class EventLoop;

//channel=一个fd+它关心的事件+就绪时间的回调
//它不认识epoll，只认识“我要读，我要写，我读到数据了”
class Channel {
public:
    using EventCallback = std::function<void()>;

    Channel(EventLoop* loop, int fd);
    ~Channel();

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    //由EventLoop在fd就绪后调用，根据revents_分发到对应回调
    void handleEvent();

    void setReadCallback(EventCallback cb) { readCallback_ = std::move(cb); }
    void setWriteCallback(EventCallback cb) { writeCallback_ = std::move(cb); }
    void setErrorCallback(EventCallback cb) { errorCallback_ = std::move(cb); }
    void setCloseCallback(EventCallback cb) { closeCallback_ = std::move(cb); }

    int fd () const     { return fd_; }
    int events() const  { return events_; }
    void setRevents(int revt) { revents_ = revt; }

    bool isNoneEvent() const { return events_ == 0; }


    void enableReading();
    void disableReading();
    void enableWriting();
    void disableWriting();
    void disableAll();

private:
    //把我关心的事情变了这件事告诉EventLoop，由它转给Poller
    void update();

    EventLoop* loop_;
    const int  fd_;
    int        events_ = 0;     //我关心什么，EPOLLIN/EPOLLOUT
    int        revents_ = 0;    //内核告诉我发生了什么

    EventCallback readCallback_;
    EventCallback writeCallback_;
    EventCallback errorCallback_;
    EventCallback closeCallback_;
};

}//namespace rts