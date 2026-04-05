cmake_minimum_required(VERSION 3.10)
project(HttpServer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -g")

# 头文件路径（所有 .h 文件都在 src/ 下）
include_directories(${PROJECT_SOURCE_DIR}/src)

# -------------------------------------------------------
# 阶段1：TCP Echo 服务器
# 用法：make server_stage1
#       ./server_stage1
#       测试：echo "hello" | nc localhost 8080
# -------------------------------------------------------
add_executable(server_stage1 src/main.cpp)
target_link_libraries(server_stage1 pthread)

# -------------------------------------------------------
# 阶段2：单线程 HTTP 服务器（阻塞式）
# 用法：make server_stage2
#       ./server_stage2
#       测试：浏览器打开 http://127.0.0.1:8080/
# -------------------------------------------------------
add_executable(server_stage2 src/main_stage2.cpp)
target_link_libraries(server_stage2 pthread)

# -------------------------------------------------------
# 最终版：epoll + 线程池 + 定时器 + 日志
# 用法：make server
#       ./server           （默认 8080 端口，4 线程）
#       ./server 9090 8    （9090 端口，8 线程）
# -------------------------------------------------------
add_executable(server src/main_final.cpp)
target_link_libraries(server pthread)
