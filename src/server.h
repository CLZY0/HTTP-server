#pragma once
#include "socket.h"
#include "epoller.h"
#include "threadpool.h"
#include "http_request.h"
#include "http_response.h"
#include "timer.h"
#include "log.h"
#include <unistd.h>
#include <cstring>
#include <unordered_map>

// ============================================================
// Server：整合所有组件的 HTTP 服务器
//
// 架构：主从 Reactor 模型
//   主线程：epoll 监听事件 → 新连接直接处理，读写事件丢给线程池
//   线程池：工作线程处理 HTTP 请求（解析 + 构造响应 + 发送）
//   定时器：小根堆管理连接超时，自动关闭空闲连接
//   日志：  异步写文件，不阻塞主线程
//
// 调用：
//   Server server(8080, 4);  // 端口8080，4个工作线程
//   server.run();            // 进入事件循环（阻塞）
// ============================================================

// 连接超时时间（毫秒）
static constexpr int TIMEOUT_MS = 30000;  // 30 秒

class Server {
public:
    Server(int port, int threadCount = 4)
        : port_(port), pool_(threadCount), epoller_() {

        // 监听 socket 设置非阻塞，才能在 epoll 里正确工作
        listenSocket_.bind(port);
        listenSocket_.listen(128);
        listenSocket_.setNonBlocking();

        // 把监听 socket 加入 epoll
        // EPOLLIN：监听可读（新连接到来）
        // EPOLLET：使用边缘触发模式（更高效）
        epoller_.addFd(listenSocket_.fd(), EPOLLIN | EPOLLET);

        LOG_INFO("Server started on port %d, thread pool size: %d",
                 port, threadCount);
    }

    // 主事件循环，阻塞运行
    void run() {
        while (true) {
            // epoll_wait 等待事件，超时时间 = 最近一个定时器的剩余时间
            // 这样可以顺便处理超时连接，不会空转
            int timeout = timer_.nextTimeout();
            int n = epoller_.wait(timeout);

            // 先清理超时连接
            timer_.tick();

            // 处理所有就绪事件
            for (int i = 0; i < n; i++) {
                int fd     = epoller_.getEventFd(i);
                uint32_t ev = epoller_.getEvents(i);

                if (fd == listenSocket_.fd()) {
                    // 监听 socket 可读 → 有新连接到来
                    handleNewConnection();
                } else if (ev & (EPOLLRDHUP | EPOLLHUP | EPOLLERR)) {
                    // 连接异常或对端关闭
                    closeConnection(fd);
                } else if (ev & EPOLLIN) {
                    // 连接可读 → 有数据到来，丢给线程池处理
                    // 注意：先从 epoll 移除，处理完再加回来，避免多线程重入
                    epoller_.delFd(fd);
                    pool_.submit([this, fd] {
                        handleRequest(fd);
                    });
                }
            }
        }
    }

private:
    // 处理新连接：accept() 拿到 connfd，注册到 epoll
    void handleNewConnection() {
        // ET 模式下需要循环 accept，直到 EAGAIN（没有新连接了）
        while (true) {
            int connfd = listenSocket_.accept();
            if (connfd < 0) {
                // EAGAIN / EWOULDBLOCK：没有更多连接了，退出循环
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;
                LOG_ERROR("accept() failed: %s", strerror(errno));
                break;
            }

            // 设置非阻塞（ET 模式必须）
            setNonBlocking(connfd);

            // 注册到 epoll 监听可读事件（ET 模式）
            epoller_.addFd(connfd, EPOLLIN | EPOLLET | EPOLLRDHUP);

            // 注册定时器，超时自动关闭
            timer_.add(connfd, TIMEOUT_MS, [this](int fd) {
                LOG_WARN("Connection timeout, closing fd=%d", fd);
                closeConnection(fd);
            });

            LOG_INFO("New connection accepted, fd=%d", connfd);
        }
    }

    // 处理 HTTP 请求（在线程池中执行）
    void handleRequest(int fd) {
        char buf[65536] = {};  // 64KB 读缓冲
        ssize_t n = 0;
        std::string rawData;

        // ET 模式：必须循环读到 EAGAIN，否则下次不会触发事件
        while (true) {
            n = read(fd, buf, sizeof(buf));
            if (n > 0) {
                rawData.append(buf, n);
            } else if (n == 0) {
                // 对端关闭连接
                closeConnection(fd);
                return;
            } else {
                if (errno == EAGAIN || errno == EWOULDBLOCK) break;  // 读完了
                LOG_ERROR("read() failed on fd=%d: %s", fd, strerror(errno));
                closeConnection(fd);
                return;
            }
        }

        if (rawData.empty()) {
            // 重新加入 epoll 等待数据
            epoller_.addFd(fd, EPOLLIN | EPOLLET | EPOLLRDHUP);
            return;
        }

        // 解析 HTTP 请求
        HttpRequest req;
        if (!req.parse(rawData)) {
            LOG_WARN("Bad HTTP request on fd=%d", fd);
            std::string resp = HttpResponse(400, "<h1>400 Bad Request</h1>").toString();
            write(fd, resp.c_str(), resp.size());
            closeConnection(fd);
            return;
        }

        LOG_INFO("[%s] %s (fd=%d)", req.method().c_str(), req.path().c_str(), fd);

        // 构造并发送响应
        bool keepAlive = req.isKeepAlive();
        HttpResponse resp = HttpResponse::fromFile(req.path(), keepAlive);
        std::string respStr = resp.toString();
        write(fd, respStr.c_str(), respStr.size());

        if (keepAlive) {
            // keep-alive：刷新定时器，继续监听这个连接
            timer_.refresh(fd, TIMEOUT_MS);
            epoller_.addFd(fd, EPOLLIN | EPOLLET | EPOLLRDHUP);
        } else {
            closeConnection(fd);
        }
    }

    // 关闭连接：从 epoll 移除，关闭 fd，清理定时器
    void closeConnection(int fd) {
        epoller_.delFd(fd);
        timer_.remove(fd);
        close(fd);
        LOG_INFO("Connection closed, fd=%d", fd);
    }

    int         port_;
    Socket      listenSocket_;
    ThreadPool  pool_;
    Epoller     epoller_;
    TimerHeap   timer_;
};
