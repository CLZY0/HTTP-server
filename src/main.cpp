// ============================================================
// 阶段1：最简单的 TCP Echo 服务器
// 功能：接受连接 → 读取数据 → 原样返回 → 关闭连接
// 测试：echo "hello" | nc localhost 8080
// ============================================================
#include "socket.h"
#include <cstdio>
#include <cstring>

int main() {
    Socket server;
    server.bind(8080);
    server.listen();
    printf("[Server] Listening on port 8080...\n");

    char buf[4096];

    while (true) {
        // accept() 阻塞等待新连接
        int connfd = server.accept();
        if (connfd < 0) {
            perror("accept");
            continue;
        }
        printf("[Server] New connection, fd=%d\n", connfd);

        // 读取客户端发来的数据
        ssize_t n = read(connfd, buf, sizeof(buf) - 1);
        if (n > 0) {
            buf[n] = '\0';
            printf("[Server] Received: %s\n", buf);
            // 原样返回（echo）
            write(connfd, buf, n);
        }

        close(connfd);
        printf("[Server] Connection closed, fd=%d\n", connfd);
    }

    return 0;
}
