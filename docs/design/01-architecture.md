# 01 · 架构

**为什么这么分层，每一层知道什么、不知道什么。**

## 分层

```mermaid
flowchart TD
    M["main<br/>消息路由 / 房间管理"] --> T["TcpTransport<br/>(ITransport 实现)"]
    T --> TC["TcpConnection<br/>读写缓冲 / 分帧"]
    TC --> CH["Channel<br/>fd + 关心的事件 + 回调"]
    CH --> EL["EventLoop"]
    EL --> P["Poller<br/>epoll"]
    EL --> TQ["TimerQueue<br/>timerfd"]
    M --> CD[Codec] --> DP[Dispatcher]
    DP --> R["Room<br/>20Hz 帧循环"]
    R --> W["core::World<br/>纯逻辑"]
```

## 每层知道什么

| 层 | 知道 | **不知道** |
|---|---|---|
| `Poller` | 哪些 fd 就绪了 | 回调是什么、业务是什么 |
| `Channel` | 这个 fd 关心读还是写、就绪时调哪个函数 | 这个 fd 是监听还是连接、消息是什么 |
| `TcpConnection` | 字节流 ⇄ 完整消息（4 字节长度前缀） | 消息里 `cmd` 是什么 |
| `TcpTransport` | 连接管理、`ConnId` 分配 | 消息内容、游戏规则 |
| `Room` | 有一个 `World`、每 50ms 推进一次 | socket、fd、`epoll` |
| `core::World` | 玩家坐标/血量/冷却 | 网络、时间、任何 IO |

## 为什么 `ITransport` 抽象在「完整消息」层

业务层唯一需要的契约是：**给我一条有边界的消息**。

- TCP 给的是**字节流**，粘包/半包要自己处理
- 可靠 UDP 天然是**消息**
- 如果把接口定在字节流，换成 UDP 时上层要重写；定在消息，上层一行不用改

代价写在 `src/net/tcp_connection.cpp`：TCP 实现内部必须做 4 字节长度前缀的分帧，多一次拷贝和一次长度解析。

## 20Hz 帧循环放在哪

放在 `Room`，**不放在 `TcpConnection`**。

`TcpConnection` 是被动的：有数据才动。而帧循环是**主动**的：即使没有任何网络事件，也要每 50ms 推进一次。

把两者混在一起，会导致「没有玩家操作时游戏就停住」。所以 `Room` 用 `EventLoop::runRepeating(50ms)` 驱动，与网络事件同处一个 loop，但互不依赖。

## 线程模型

**当前是单线程**：监听、粘包、协议解析、20Hz 逻辑、快照广播，全部在同一个 `EventLoop` 线程里。

这样做的理由：

1. 没有跨线程共享，`Room` 和 `core::World` 不需要任何锁
2. 逻辑顺序完全确定——不会出现「这一帧的输入被另一个线程插队」
3. 代码少一半，bug 少一个数量级

代价：只用单核；一旦某帧的计算变重（比如 100 个玩家），就会阻塞 IO。

**扩展路径（未实现）**：

- 按房间分片：不同 `Room` 跑在不同 `EventLoop` 上，中间用队列传消息
- 主从 Reactor：`main` 只 accept，`sub` 各跑一个 `epoll`

## 一次消息的完整路径

```
内核 socket 可读
  → epoll_wait 返回
  → Poller::fillActiveChannels：把 revents 写进 Channel，收集活跃列表
  → Channel::handleEvent：按 revents 调 readCallback_
  → TcpConnection::handleRead：readFd 读入 Buffer，循环拆 4 字节长度前缀
  → messageCallback_（由 TcpTransport 注入）
  → TcpTransport::onFrame → ITransport::Callbacks::onMessage
  → main：Codec::decode → Dispatcher::dispatch
  → 对应 handler（kLogin / kEnterRoom / kInput）
```

**一共 8 层，但每一层只做一件事。** 这条链同时也是排查问题的定位顺序：先确认 fd 是否就绪，再看帧是否完整，最后看命令是否被路由到。
