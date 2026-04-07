// ============================================================
// 最终版 main_final.cpp：启动完整的 HTTP 服务器
// 包含：epoll + 线程池 + 定时器 + 异步日志
// ============================================================
#include "server.h"
#include "log.h"
#include <csignal>
#include <cstdlib>
#include <algorithm>
#include <thread>

// 捕获 Ctrl+C，优雅退出
void signalHandler(int sig)
{
    if (sig == SIGINT)
    {
        LOG_INFO("Server shutting down...");
        exit(0);
    }
}

int main(int argc, char *argv[])
{
    // 初始化日志（同时输出到终端和文件）
    Log::instance().init("logs/server.log");

    // 捕获 Ctrl+C
    signal(SIGINT, signalHandler);

    // 忽略 SIGPIPE：对端关闭时 write() 不会让进程崩溃
    signal(SIGPIPE, SIG_IGN);

    int port = 8080;
    unsigned int hc = std::thread::hardware_concurrency();
    int threadCount = static_cast<int>(hc == 0 ? 16 : std::max(16u, hc * 2));

    // 支持命令行参数：./server 9090 8
    if (argc >= 2)
        port = std::atoi(argv[1]);
    if (argc >= 3)
        threadCount = std::atoi(argv[2]);

    try
    {
        Server server(port, threadCount);
        server.run();
    }
    catch (const std::exception &e)
    {
        LOG_ERROR("Fatal error: %s", e.what());
        return 1;
    }

    return 0;
}
