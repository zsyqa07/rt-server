# rt-server

C++17 实时对战游戏服务端：epoll Reactor + 可插拔传输层 + 服务器权威 20Hz 固定帧循环。

两个玩家进房后，服务器每 50ms 推进一次战斗状态并广播快照。
重点不在玩法（32×32 方格、移动/普攻/技能），而在于网络层、消息分帧、固定帧循环与确定性。

[![ci](https://github.com/zsyqa07/rt-server/actions/workflows/ci.yml/badge.svg)](https://github.com/zsyqa07/rt-server/actions/workflows/ci.yml)

## 快速开始

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
./build/rts_server
```

启动后终端会打印实际监听端口（传 0 由内核分配），例如 `listening on 41234`。

另开两个终端，两个玩家进房：

```bash
python3 scripts/play.py 41234 alice 2   # 方向 2 = 向右
python3 scripts/play.py 41234 bob   6   # 方向 6 = 向左
```

两个终端会同时打印同一份帧状态，帧号以 20Hz 递增：

```
[alice] f   1 P1(5,4)hp=100cd=0  P2(19,20)hp=100cd=0
[bob]   f   1 P1(5,4)hp=100cd=0  P2(19,20)hp=100cd=0
```

演示录像：[`docs/demo.cast`](docs/demo.cast)。本地回放：`asciinema play docs/demo.cast`（需先安装 asciinema ）。

---

## 功能范围

**已实现**

| 模块 | 内容 |
|---|---|
| 网络层 | epoll 边缘触发、EventLoop、Channel、Poller、非阻塞 socket |
| 连接管理 | `TcpConnection`：读写缓冲、4 字节长度分帧、16MB 背压上限、优雅关闭 |
| 传输层 | `ITransport` 抽象接口，**已实现 TCP** |
| 定时器 | timerfd + 有序定时器队列，支持一次性与重复定时器 |
| 心跳 | 空闲超时检测，超时主动断开连接 |
| 协议 | 二进制消息（`cmd` + `seq` + payload），编解码 + 命令路由 |
| 游戏逻辑 | `core::World` 纯函数逻辑，全整数运算，无浮点、无随机 |
| 帧循环 | 服务器权威 20Hz 固定帧，全量快照广播 |
| 房间 | 1v1 匹配（先进先出），玩家掉线则房间结束 |
| 测试 | 9 个测试可执行文件，`ctest` 全绿 |

**未实现**（详见 §已知限制）

RUDP 可靠传输、Lua 热更新、多 IO 线程、客户端逻辑预测、反外挂、压测数据。

---

## 架构

```mermaid
flowchart TD
    C["客户端<br/>scripts/play.py"] -->|TCP| A[Acceptor]
    A --> T["TcpTransport<br/>ITransport 实现"]
    T --> TC["TcpConnection<br/>读写缓冲 / 分帧 / 背压"]
    TC --> EL[EventLoop]
    EL --> P["Poller<br/>epoll ET"]
    EL --> TQ["TimerQueue<br/>timerfd"]
    TC -->|完整消息| CD[Codec]
    CD --> DP["Dispatcher<br/>cmd 路由"]
    DP --> R["Room<br/>20Hz 帧循环"]
    R --> W["core::World<br/>纯函数逻辑"]
    R -->|快照广播| TC
```

三个关键边界：

- **Poller 不认识回调**，只回答「哪些 fd 就绪了」；回调挂在 Channel 上。
- **TcpConnection 不认识协议**，只保证「一条有边界的消息完整到达」。
- **Room 不认识 socket**，它只调用 `send(connId, bytes)`。

设计细节见 [01-architecture.md](docs/design/01-architecture.md)；epoll 与对象生命周期见 [02-reactor.md](docs/design/02-reactor.md)。

---

## 构建

| 项 | 要求 |
|---|---|
| 系统 | Linux（依赖 `epoll` / `timerfd` / `eventfd`） |
| 编译器 | g++ 或 clang++，需支持 C++17 |
| CMake | ≥ 3.20 |

```bash
cmake -B build -S . -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## 测试

```bash
ctest --test-dir build --output-on-failure
```

| 测试 | 验证什么 |
|---|---|
| `eventloop` | 跨线程投递任务能唤醒 loop 并执行 |
| `buffer` | 追加/消费/扩容、`readFd` 从真实 socket 读取 |
| `tcp_connection` | 单帧、粘包两帧、半包补齐 |
| `transport` | `ITransport` 端到端回显、连接与关闭回调 |
| `timer` | 乱序注册按到期时间执行、重复定时器、0 延迟定时器 |
| `heartbeat` | 空闲超时后主动断开，客户端收到 EOF |
| `protocol` | 编解码往返、空/大 payload、短包拒绝、命令路由 |
| `world` | 移动/边界/命中/冷却/结算，同输入序列哈希一致 |
| `room` | 20Hz 广播、快照可解码、位置随输入推进 |

---

## 设计取舍

**① 单线程 Reactor，而不是主从多线程**

EventLoop 单线程处理所有 IO 与逻辑，没有业务锁。代价是只用单核，吞吐上限取决于单核能力；
换来的是逻辑顺序完全确定，没有跨线程竞态。扩展路径（按房间分片、多 IO 线程）尚未实现。

**② `ITransport` 抽象在「完整消息」层，而不是字节流**

业务层唯一需要的契约是「一条消息完整到达」。TCP 给的是字节流，要自己处理粘包；可靠 UDP 天生是消息。
在「消息」这一层统一后，上层不需要知道底下是什么。代价是 TCP 实现内部要做长度前缀分帧。

**③ 服务器权威 20Hz 固定帧，而不是帧同步（lockstep）**

本项目客户端**不运行游戏逻辑**，只接收并渲染快照，因此这是**状态同步**，不是帧同步。
真正的帧同步要求客户端跑同一份确定性逻辑、服务器只转发输入。`core::World` 已按这个前提写成纯函数，
但客户端侧预测尚未实现。详见 [docs/design/03-tick-and-determinism.md](docs/design/03-tick-and-determinism.md)。

**④ 定时器用 timerfd + 有序定时器队列**

把定时器变成「可读的 fd」，直接挂进现有 epoll，不需要额外线程或轮询。
插入 O(log n)、取消 O(1)。此规模下不需要时间轮。

**⑤ 游戏逻辑做成纯函数**

`applyInput(World&, playerId, Input)` 无浮点、无随机、无系统调用。
同一输入序列重复执行，状态哈希逐位一致——这是可测试、可回放、可预测的前提。

---

## 目录结构

```
rt-server/
├── CMakeLists.txt
├── src/
│   ├── base/        # 单调时钟等基础工具
│   ├── net/         # EventLoop / Poller / Channel / Buffer / TcpConnection / ITransport / TimerQueue
│   ├── protocol/    # 消息编解码、命令分发、帧快照编解码
│   ├── core/        # 纯逻辑：World / Input / 确定性哈希（不依赖网络）
│   ├── game/        # Room：20Hz 帧循环，连接 core 与 net
│   └── main/        # 服务器入口：消息路由 + 房间管理
├── scripts/         # Python 演示与测试客户端
├── tests/unit/      # 单元测试（自制 CHECK 宏，无第三方依赖）
└── docs/
    ├── design/      # 设计说明
    └── demo.cast    # 演示录像
```

---

## 已知限制

当前不具备的能力：

| 限制 | 说明 |
|---|---|
| RUDP 未实现 | `ITransport` 接口已预留，`RudpTransport` 尚未编写 |
| Lua 热更新未实现 | 战斗逻辑在 C++ 的 `core::World` 中，没有脚本层 |
| 单线程 | 没有多 IO 线程 / 线程池，并发上限受单核限制 |
| 客户端无逻辑预测 | 客户端只渲染快照，没有本地预测与回滚 |
| 无压测数据 | 尚未做可信压测：现有 Python 客户端会先成为瓶颈，需改用流水线或多进程客户端 |
| 定时器取消缺陷 | 在定时器自身回调内调用 `cancel` 不生效（到期实例已从队列摘出），当前由析构函数兜底 |
| 协议无版本协商 | 没有 magic / version 字段，客户端与服务端版本必须一致 |
| 无加密、无鉴权 | 登录仅做字符串比对，不适用于真实环境 |

---

## License

MIT
