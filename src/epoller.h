#pragma once
#include <sys/epoll.h>
#include <unistd.h>
#include <vector>
#include <stdexcept>

// ============================================================
// Epoller：封装 Linux epoll，管理多个 fd 的 I/O 事件监听
//
// 使用流程：
//   1. 构造 Epoller，内部创建 epoll 实例（epfd_）
//   2. addFd() 注册要监听的 fd
//   3. wait() 阻塞等待，返回就绪的事件数量
//   4. 通过 getEventFd(i) / getEvents(i) 取出就绪事件
// ============================================================

class Epoller {
public:
    explicit Epoller(int maxEvents = 1024)
        : events_(maxEvents) {
        // epoll_create1(0) 创建 epoll 实例，返回 epfd
        epfd_ = epoll_create1(0);
        if (epfd_ < 0) throw std::runtime_error("epoll_create1() failed");
    }

    ~Epoller() {
        if (epfd_ >= 0) close(epfd_);
    }

    // 添加 fd 到 epoll 监听，events 是监听的事件类型
    // 常用：EPOLLIN（可读）| EPOLLET（ET 模式）
    bool addFd(int fd, uint32_t events) {
        epoll_event ev{};
        ev.data.fd = fd;
        ev.events  = events;
        return epoll_ctl(epfd_, EPOLL_CTL_ADD, fd, &ev) == 0;
    }

    // 修改 fd 的监听事件（比如从只读改成可读+可写）
    bool modFd(int fd, uint32_t events) {
        epoll_event ev{};
        ev.data.fd = fd;
        ev.events  = events;
        return epoll_ctl(epfd_, EPOLL_CTL_MOD, fd, &ev) == 0;
    }

    // 从 epoll 中移除 fd（连接关闭时调用）
    bool delFd(int fd) {
        return epoll_ctl(epfd_, EPOLL_CTL_DEL, fd, nullptr) == 0;
    }

    // 等待事件，timeout=-1 表示永久阻塞直到有事件
    // 返回就绪的事件数量
    int wait(int timeout = -1) {
        return epoll_wait(epfd_, events_.data(),
                          static_cast<int>(events_.size()), timeout);
    }

    // 取第 i 个就绪事件的 fd
    int getEventFd(size_t i) const { return events_[i].data.fd; }

    // 取第 i 个就绪事件的类型（EPOLLIN / EPOLLOUT / EPOLLERR 等）
    uint32_t getEvents(size_t i) const { return events_[i].events; }

private:
    int epfd_;
    std::vector<epoll_event> events_;  // 存储就绪事件的数组
};
