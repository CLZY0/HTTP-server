#pragma once
#include <sys/socket.h>
#include <netinet/in.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdexcept>
#include <cstring>

// 封装 Linux socket，RAII 管理文件描述符
// 析构时自动 close(fd_)，不会泄漏
class Socket {
public:
    Socket() {
        fd_ = socket(AF_INET, SOCK_STREAM, 0);
        if (fd_ < 0) throw std::runtime_error("socket() failed");

        // 允许端口复用：服务器重启后不用等 TIME_WAIT 结束
        int opt = 1;
        setsockopt(fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
    }

    // 禁止拷贝（fd 不能被两个对象同时管理）
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    ~Socket() {
        if (fd_ >= 0) close(fd_);
    }

    // 绑定端口
    void bind(int port) {
        struct sockaddr_in addr{};
        addr.sin_family      = AF_INET;
        addr.sin_port        = htons(port);   // 主机字节序 → 网络字节序
        addr.sin_addr.s_addr = INADDR_ANY;    // 监听所有网卡

        if (::bind(fd_, (sockaddr*)&addr, sizeof(addr)) < 0)
            throw std::runtime_error("bind() failed");
    }

    // 开始监听，backlog 是内核等待队列的最大长度
    void listen(int backlog = 128) {
        if (::listen(fd_, backlog) < 0)
            throw std::runtime_error("listen() failed");
    }

    // 接受一个新连接，返回连接的 fd（阻塞等待）
    int accept() {
        int connfd = ::accept(fd_, nullptr, nullptr);
        return connfd;  // 失败返回 -1，由调用方处理
    }

    // 设置 fd 为非阻塞（epoll ET 模式必须设置）
    void setNonBlocking() {
        int flags = fcntl(fd_, F_GETFL, 0);
        fcntl(fd_, F_SETFL, flags | O_NONBLOCK);
    }

    int fd() const { return fd_; }

private:
    int fd_;
};

// 独立函数：对任意 fd 设置非阻塞
inline void setNonBlocking(int fd) {
    int flags = fcntl(fd, F_GETFL, 0);
    fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}
