#pragma once
#include <string>
#include <queue>
#include <mutex>
#include <condition_variable>
#include <thread>
#include <fstream>
#include <cstdio>
#include <cstdarg>
#include <ctime>

// ============================================================
// Log：异步日志系统（单例模式）
//
// 设计：
//   - 主线程调用 write() 把日志字符串放入 BlockQueue
//   - 独立的 log 线程从队列取出，写入文件
//   - 两者通过 mutex + condition_variable 解耦
//   - 同时在终端打印，方便开发调试
//
// 使用宏简化调用：
//   LOG_INFO("New connection, fd=%d", connfd);
//   LOG_WARN("Connection timeout, fd=%d", fd);
//   LOG_ERROR("read() failed: %s", strerror(errno));
// ============================================================

class Log {
public:
    // 单例：使用 C++11 静态局部变量，线程安全
    static Log& instance() {
        static Log inst;
        return inst;
    }

    // 初始化：设置日志文件路径（不调用则只输出到终端）
    void init(const std::string& filePath = "") {
        if (!filePath.empty()) {
            file_.open(filePath, std::ios::app);
        }
    }

    // 写日志（支持 printf 风格格式化）
    void write(const char* level, const char* fmt, ...) {
        // 格式化用户消息
        char msgBuf[2048];
        va_list args;
        va_start(args, fmt);
        vsnprintf(msgBuf, sizeof(msgBuf), fmt, args);
        va_end(args);

        // 加时间戳和级别前缀
        char timeBuf[64];
        time_t t = time(nullptr);
        struct tm* tm_info = localtime(&t);
        strftime(timeBuf, sizeof(timeBuf), "%Y-%m-%d %H:%M:%S", tm_info);

        char logLine[2200];
        snprintf(logLine, sizeof(logLine), "[%s][%s] %s\n", timeBuf, level, msgBuf);

        // 先打印到终端（直接输出，不经过队列）
        fputs(logLine, stdout);

        // 放入队列，让 log 线程异步写文件
        if (file_.is_open()) {
            std::unique_lock<std::mutex> lock(mutex_);
            queue_.push(logLine);
            cond_.notify_one();
        }
    }

    ~Log() {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            stop_ = true;
        }
        cond_.notify_all();
        if (logThread_.joinable()) logThread_.join();
        if (file_.is_open()) file_.close();
    }

private:
    Log() : stop_(false) {
        // 启动 log 线程
        logThread_ = std::thread([this] {
            while (true) {
                std::string line;
                {
                    std::unique_lock<std::mutex> lock(mutex_);
                    cond_.wait(lock, [this] {
                        return stop_ || !queue_.empty();
                    });
                    if (stop_ && queue_.empty()) return;
                    line = std::move(queue_.front());
                    queue_.pop();
                }
                // 写文件（锁外操作，不阻塞主线程入队）
                if (file_.is_open()) {
                    file_ << line;
                    file_.flush();
                }
            }
        });
    }

    std::ofstream           file_;
    std::queue<std::string> queue_;
    std::mutex              mutex_;
    std::condition_variable cond_;
    std::thread             logThread_;
    bool                    stop_;
};

// 使用宏简化调用，__VA_ARGS__ 传递可变参数
#define LOG_INFO(fmt, ...)  Log::instance().write("INFO",  fmt, ##__VA_ARGS__)
#define LOG_WARN(fmt, ...)  Log::instance().write("WARN",  fmt, ##__VA_ARGS__)
#define LOG_ERROR(fmt, ...) Log::instance().write("ERROR", fmt, ##__VA_ARGS__)
