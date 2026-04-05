#pragma once
#include <chrono>
#include <queue>
#include <unordered_map>
#include <functional>

using Clock    = std::chrono::steady_clock;
using TimePoint = Clock::time_point;
using Ms       = std::chrono::milliseconds;

// ============================================================
// TimerHeap：基于小根堆的定时器，用于关闭超时连接
//
// 设计：
//   - 每个连接加入时设置一个过期时间点
//   - tick() 检查堆顶，把已过期的连接关闭
//   - refresh() 连接有新数据时重置超时（通过懒删除实现）
//   - nextTimeout() 返回距离下次超时的毫秒数（给 epoll_wait 用）
//
// 懒删除：不直接删堆内节点（代价高），而是给每个 fd 存最新版本号
// 堆中版本号不一致的节点弹出时直接丢弃
// ============================================================

struct TimerNode {
    int fd;
    TimePoint expire;
    int version;  // 用于懒删除

    // 小根堆需要：过期时间早的排在堆顶
    bool operator>(const TimerNode& o) const {
        return expire > o.expire;
    }
};

class TimerHeap {
public:
    // 添加/刷新一个 fd 的超时，timeoutMs 毫秒后过期
    void add(int fd, int timeoutMs, std::function<void(int)> callback) {
        callbacks_[fd] = std::move(callback);
        refresh(fd, timeoutMs);
    }

    // 连接有新数据时调用，重置超时计时
    void refresh(int fd, int timeoutMs = 30000) {
        int ver = ++versions_[fd];  // 版本号+1，旧节点自动失效
        heap_.push({fd, Clock::now() + Ms(timeoutMs), ver});
    }

    // 移除 fd（连接正常关闭时调用）
    void remove(int fd) {
        versions_[fd] = -1;  // 版本号设为 -1，堆中节点弹出时丢弃
        callbacks_.erase(fd);
    }

    // 清理所有已过期的连接，由主循环定期调用
    void tick() {
        while (!heap_.empty()) {
            const TimerNode& top = heap_.top();

            // 版本号不一致 → 这是旧节点，直接丢弃
            if (versions_.count(top.fd) && versions_[top.fd] != top.version) {
                heap_.pop();
                continue;
            }

            // 堆顶还没过期 → 后面的也没过期，停止
            if (top.expire > Clock::now()) break;

            // 过期了，执行回调（通常是关闭连接）
            int fd = top.fd;
            heap_.pop();
            if (callbacks_.count(fd)) {
                callbacks_[fd](fd);  // 关闭连接
                callbacks_.erase(fd);
                versions_.erase(fd);
            }
        }
    }

    // 返回距离下一个超时还有多少毫秒（用于 epoll_wait 的 timeout 参数）
    // 返回 -1 表示没有定时器，epoll 可以永久等待
    int nextTimeout() const {
        // 跳过失效节点找到真正最近的
        // 注意：这里简化处理，实际最小有效超时需要额外维护
        if (heap_.empty()) return -1;
        auto diff = heap_.top().expire - Clock::now();
        auto ms = std::chrono::duration_cast<Ms>(diff).count();
        return ms < 0 ? 0 : static_cast<int>(ms);
    }

private:
    // 小根堆：用 greater<TimerNode> 让过期时间早的排堆顶
    std::priority_queue<TimerNode,
        std::vector<TimerNode>,
        std::greater<TimerNode>> heap_;

    std::unordered_map<int, int>                  versions_;   // fd → 当前版本号
    std::unordered_map<int, std::function<void(int)>> callbacks_; // fd → 超时回调
};
