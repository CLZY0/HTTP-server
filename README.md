# HTTP Server

**项目概述**

基于 epoll + 线程池实现的高性能 HTTP/1.1 服务器，支持 GET/POST 请求解析与静态资源访问。采用 Reactor 模型、异步日志与小根堆定时器管理空闲连接，面向高并发场景进行了多项优化以提升吞吐和稳定性。

**主要特性**

- 支持 HTTP/1.1（Keep-Alive）与基本的 GET/POST 请求解析。
- 静态资源读取（resources/ 目录），带简单的内存缓存以避免重复磁盘 I/O。
- Reactor 架构：主线程使用 epoll 监听事件，工作线程池负责请求处理。
- 小根堆实现的定时器（TimerHeap），用于连接超时管理（可配置）。
- 异步日志（Log 单例 + 后台写线程），避免在热路径阻塞主线程。
- 多项工程与运行优化，针对 wrk 压测场景进行了快速响应路径与写回可靠性改进。

**项目历史（简要）**

最初版本为学习与分阶段演进实现：

- 阶段1：TCP Echo（最简）
- 阶段2：阻塞式单线程 HTTP 服务器（简单的请求解析与静态文件返回）
- 最终版：epoll + 线程池 + 定时器 + 异步日志，面向高并发优化

当前仓库以最终版为主（入口为 `src/main_final.cpp`）。

**代码结构**

- `CMakeLists.txt` — 构建脚本，默认生成 `server` 可执行文件（位于 `build/server`）。
- `src/` — 源码目录：
	- `main_final.cpp` — 最终版程序入口，支持命令行指定端口与线程数。
	- `server.h` — Server 主类，整合 Socket、Epoll、线程池、定时器与日志。
	- `socket.h` — 套接字封装与非阻塞设置工具。
	- `epoller.h` — epoll 封装。
	- `threadpool.h` — 固定大小线程池实现。
	- `timer.h` — 基于小根堆的定时器实现（TimerHeap）。
	- `http_request.h` — HTTP 请求解析器（请求行、头部、简单 body 支持）。
	- `http_response.h` — HTTP 响应生成器，并实现静态文件缓存与 Content-Type 猜测。
	- `log.h` — 异步日志（后台线程写文件 + 终端输出宏）。
- `resources/` — 静态资源目录（包含 `index.html` 等）。
- `build/` — CMake 构建输出目录（推荐使用 repo 根目录运行可执行文件，以保证相对资源路径正确）。

**构建与运行**

在 Linux 环境下，使用 CMake 生成构建目录并编译：

```bash
cmake -S . -B build
make -C build -j$(nproc)
```

运行服务器（默认端口 8080，线程数为 CPU 核心数或更高的稳妥默认）：

```bash
# 在仓库根目录运行，确保能正确访问 resources/
./build/server            # 使用默认端口与线程数
./build/server 9090 16    # 指定端口与 16 个工作线程
```

若 VS Code CMake Tools 无法识别目标，可用回退命令：

```bash
make -C build -j$(nproc)
```

**运行检查**

可用 curl 快速验证首页：

```bash
curl -i http://localhost:8080/
```

注意：因为静态资源路径使用相对路径 `resources/...`，请在仓库根目录运行可执行文件（`./build/server`），以避免 404。

**性能与压测记录（重要）**

针对不同开发/优化阶段，使用 `wrk` 进行压测并记录关键数据：

- 基线（早期未缓存/未优化版本）：
	- 参数：`wrk -t4 -c500 -d15s http://localhost:8080/`
	- 结果示例：Requests/sec ≈ 348（I/O 与日志成为瓶颈）

- 首轮优化（增加静态文件缓存、减少热路径日志、改进写回逻辑）：
	- 参数：`wrk -t4 -c500 -d30s http://localhost:8080/`
	- 结果示例：Requests/sec ≈ 9423（大幅提升）

- 面向更高并发（10k 连接）稳定性调优：
	- 参数：`wrk -t4 -c10000 -d60s http://localhost:8080/`
	- 发现点：默认工作线程较少或监听队列不足会导致超时或尾延迟。
	- 调优：将 listen backlog 增至 4096、线程数提升到 >=16、为 `GET /` 添加预构建响应快速路径等。
	- 最终稳定化测试结果：Requests/sec ≈ 21032（1分钟，10k 连接），平均延迟显著降低且无 socket 错误。

**已实施的关键优化列表**

1. 静态文件内存缓存：减少磁盘 I/O，缓存内容与 Content-Type。
2. 热路径日志移除或异步化：避免在请求路径打印大量日志。
3. 写回可靠性：`writeAll` 循环/`send(MSG_NOSIGNAL)` 处理 EINTR/EAGAIN，减少丢包与错误。
4. 监听队列与线程池规模调整：`listen(backlog=4096)`、线程数默认较高以应对大量并发。
5. 针对 wrk 场景的快速路径：对常见 `GET /` 请求使用预构建响应，减少解析与内存分配开销。

**运行与压测示例命令**

1) 编译：

```bash
cmake -S . -B build && make -C build -j$(nproc)
```

2) 运行：

```bash
./build/server           # 默认端口与线程数
./build/server 8080 16   # 指定 16 个工作线程
```

3) 本地压测样例（10k 并发、60s）：

```bash
wrk -t4 -c10000 -d60s http://localhost:8080/
```

**调优与部署注意事项**

- 在生产环境下，考虑将静态资源放到专门的静态服务器或 CDN，以进一步降低应用服务器负载。
- 日志文件路径、线程数与定时器策略应结合目标机器的 CPU/内存与连接模型进行配置化调整。
- 若要支持 HTTPS，应在监听层引入 TLS 终端或使用反向代理（nginx/Envoy）终止 TLS，再将明文流量转发到本服务器。

**文件许可**

本项目采用 MIT 许可证（见 `LICENSE`）。

**联系方式与贡献**

该项目适合作为学习、教学或小规模服务的基础框架，欢迎基于当前实现进行扩展、稳定性强化或集成更多协议特性。

