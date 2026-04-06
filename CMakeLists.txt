cmake_minimum_required(VERSION 3.10)
project(HttpServer)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 编译选项
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -g")

# 头文件路径（所有 .h 文件都在 src/ 下）
include_directories(${PROJECT_SOURCE_DIR}/src)

# -------------------------------------------------------
# 最终版：epoll + 线程池 + 定时器 + 日志
# 用法：make server
#       ./server           （默认 8080 端口，4 线程）
#       ./server 9090 8    （9090 端口，8 线程）
# -------------------------------------------------------
add_executable(server src/main_final.cpp)
target_link_libraries(server pthread)
