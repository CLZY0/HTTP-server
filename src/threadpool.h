#pragma once
#include <thread>
#include <mutex>
#include <condition_variable>
#include <queue>
#include <functional>
#include <vector>
#include <stdexcept>

// ============================================================
// ThreadPool：固定大小线程池
//
// 设计：
//   - 构造时创建 threadCount 个工作线程，一直运行
//   - submit() 把任务（std::function<void()>）放入任务队列
//   - 工作线程用 condition_variable 等待任务，有任务立刻取走执行
//   - 析构时设 stop_=true，唤醒所有线程，等待它们退出
//
// 使用：
//   ThreadPool pool(4);
//   pool.submit([connfd]() { handleConnection(connfd); });
// ============================================================

class ThreadPool {
public:
    explicit ThreadPool(int threadCount = 4) : stop_(false) {
        if (threadCount <= 0) throw std::invalid_argument("threadCount must > 0");

        // 创建 threadCount 个工作线程
        for (int i = 0; i < threadCount; i++) {
            threads_.emplace_back([this] {
                workerLoop();  // 每个线程都跑这个函数
            });
        }
    }

    // 禁止拷贝
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    // 提交任务：任何可调用对象（lambda、函数指针）都可以
    // 用模板 + 完美转发避免不必要的拷贝
    template<typename F>
    void submit(F&& task) {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            if (stop_) throw std::runtime_error("ThreadPool is stopped");
            tasks_.emplace(std::forward<F>(task));
        }
        // 唤醒一个等待中的工作线程
        cond_.notify_one();
    }

    ~ThreadPool() {
        {
            std::unique_lock<std::mutex> lock(mutex_);
            stop_ = true;
        }
        // 唤醒所有线程，让它们检查 stop_ 后退出
        cond_.notify_all();

        // 等待所有线程执行完毕
        for (auto& t : threads_) {
            if (t.joinable()) t.join();
        }
    }

private:
    // 工作线程的主循环：不断从队列取任务执行
    void workerLoop() {
        while (true) {
            std::function<void()> task;
            {
                std::unique_lock<std::mutex> lock(mutex_);

                // 等待条件：stop_ 为 true，或任务队列非空
                // 用 while 而不是 if，防止虚假唤醒（spurious wakeup）
                cond_.wait(lock, [this] {
                    return stop_ || !tasks_.empty();
                });

                // 如果是 stop 信号且队列已空，线程退出
                if (stop_ && tasks_.empty()) return;

                // 取出一个任务（移动语义，避免拷贝）
                task = std::move(tasks_.front());
                tasks_.pop();
            }
            // 锁释放后执行任务，不阻塞其他线程取任务
            task();
        }
    }

    std::vector<std::thread>            threads_;  // 工作线程
    std::queue<std::function<void()>>   tasks_;    // 任务队列
    std::mutex                          mutex_;    // 保护任务队列
    std::condition_variable             cond_;     // 线程间同步
    bool                                stop_;     // 停止标志
};
