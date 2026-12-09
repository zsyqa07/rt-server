# 02 · Reactor 与 epoll

**ET 读循环、`data.ptr` 的生命周期、`writing_` 标志。**

## 三个对象的分工

```
Poller    —— 只负责 epoll_wait，返回「哪些 fd 就绪」
Channel   —— 一个 fd + 关心的事件 + 就绪时的回调
EventLoop —— 循环：poll → 分发 → 执行挂起任务
```

`Poller` 内部维护 `std::map<int, Channel*>`（fd → Channel），因为它需要知道某个 fd
**是否已经注册过**，从而决定用 `EPOLL_CTL_ADD` 还是 `EPOLL_CTL_MOD`。

这个判断不能交给 `Channel`：一旦 `Channel` 自己也记「我注册过没有」，两边状态就可能不一致。

## 为什么 ET 必须读到 EAGAIN

`Poller` 注册时用 `EPOLLET`（边缘触发）。ET 的语义是：**只在状态变化时通知一次**。

```cpp
// src/net/buffer.cpp
const ssize_t n = ::readv(fd, vec, iovcnt);
if (n < 0) {
    *savedErrno = errno;   // EAGAIN / EWOULDBLOCK 是正常出口
    return 0;
}
```

`TcpConnection::handleRead` 对返回值的处理：

```cpp
if (n == 0) {
    if (savedErrno == 0)              → 对端关闭，走 handleClose
    else if (EAGAIN || EWOULDBLOCK)   → 读空了，正常返回
    else if (EINTR)                   → 被打断，正常返回
    else                              → 真错误
}
```

**如果不读到 `EAGAIN` 会怎样**：内核缓冲区里还剩数据，但「从不可读变成可读」这个边沿已经消费掉了，
ET 不会再通知你。表现是**这条连接从此收不到数据，但看起来还活着**——极难排查。

同理，`Acceptor::handleRead` 里 `accept4` 也必须循环到失败为止，否则一次性涌入多个连接时会漏掉后面几个。

## `data.ptr` 与对象生命周期

`epoll_event` 里存的是 **`Channel*` 裸指针**：

```cpp
ev.data.ptr = channel;
```

好处是 `epoll_wait` 返回后不需要再查一次 map，直接拿对象。

代价是一条硬约束：

> **`Channel` 销毁前必须先从 epoll 摘除。**

否则内核里留着指向已释放对象的指针，下一次 `epoll_wait` 返回它，直接段错误。

这条约束落在 `~Channel()` 里：

```cpp
Channel::~Channel() {
    loop_->removeChannel(this);   // epoll_ctl(DEL) + 从 map 删除
}
```

`Poller::removeChannel` 做成幂等的（找不到就直接返回），因为同一个 `Channel` 可能被显式摘除一次、
析构时再摘一次。

## 关闭顺序：先摘事件，再关 fd

`TcpConnection` 的析构函数：

```cpp
TcpConnection::~TcpConnection() {
    channel_.reset();   // 先从 epoll 摘除
    ::close(fd_);       // 再关 fd
}
```

反过来的话，`removeChannel` 会对着一个已关闭的 fd 调 `epoll_ctl(DEL)`，得到 `EBADF`——
不会崩，但日志里会留假错误，干扰后续排查。

同样的模式在 `~EventLoop()` 里也出现：`wakeupChannel_.reset()` 先，`::close(wakeupFd_)` 后。

## `writing_` 标志为什么必需

`send` 写完数据后，如果一次没写完，需要关注可写事件：

```cpp
if (!writing_) {
    writing_ = true;
    channel_->enableWriting();   // 内部是 epoll_ctl(MOD)
}
```

如果不加 `writing_`，每次 `send` 都调一次 `enableWriting`，就是每次都做一次 `epoll_ctl`。
而 socket 绝大多数时间是「可写」的，`epoll_wait` 会不停返回可写事件——**CPU 空转**。

写完之后：

```cpp
if (outputBuffer_.readableBytes() == 0) {
    writing_ = false;
    channel_->disableWriting();   // 取消关注
}
```

## `EINTR` 不能当错误

`epoll_wait` 返回 -1 且 `errno == EINTR`，表示被信号打断，是**正常现象**（SIGCHLD、SIGWINCH 都会）。

```cpp
if (numEvents < 0 && errno != EINTR) {
    ::perror("epoll_wait");
}
```

当成错误处理的话，一个无关信号就能把服务器打死。这是经典线上事故。

## 已知取舍

| 选择 | 代价 |
|---|---|
| ET（边缘触发） | 必须严格读到 EAGAIN，写错就静默丢事件 |
| `data.ptr` 存裸指针 | 析构顺序被约束死，必须 `removeChannel` |
| 单线程 EventLoop | 无法利用多核；一帧计算变重会阻塞 IO |
| 4 字节长度前缀分帧 | 每帧多 4 字节，且需要一次长度解析 |
