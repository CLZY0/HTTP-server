// ============================================================
// 阶段2：单线程 HTTP 服务器（阻塞式，每次处理一个请求）
// 功能：解析 HTTP 请求 → 返回静态文件
// 测试：浏览器打开 http://虚拟机IP:8080/
// ============================================================
#include "socket.h"
#include "http_request.h"
#include "http_response.h"
#include <cstdio>

// 处理单个 HTTP 请求：读数据 → 解析 → 构造响应 → 发送
void handleConnection(int connfd) {
    char buf[8192] = {};
    ssize_t n = read(connfd, buf, sizeof(buf) - 1);

    if (n <= 0) {
        close(connfd);
        return;
    }

    // 解析 HTTP 请求
    HttpRequest req;
    if (!req.parse(std::string(buf, n))) {
        // 解析失败，返回 400
        std::string resp = HttpResponse(400, "<h1>Bad Request</h1>").toString();
        write(connfd, resp.c_str(), resp.size());
        close(connfd);
        return;
    }

    printf("[%s] %s\n", req.method().c_str(), req.path().c_str());

    // 构造响应并发送
    bool keepAlive = req.isKeepAlive();
    HttpResponse resp = HttpResponse::fromFile(req.path(), keepAlive);
    std::string respStr = resp.toString();
    write(connfd, respStr.c_str(), respStr.size());

    close(connfd);
}

int main() {
    Socket server;
    server.bind(8080);
    server.listen();
    printf("[Server] Listening on http://0.0.0.0:8080\n");
    printf("[Server] Open browser: http://127.0.0.1:8080/\n");

    while (true) {
        int connfd = server.accept();
        if (connfd < 0) {
            perror("accept");
            continue;
        }
        handleConnection(connfd);
    }

    return 0;
}
