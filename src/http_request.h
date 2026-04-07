#pragma once
#include <string>
#include <unordered_map>
#include <sstream>
#include <algorithm>

// ============================================================
// HttpRequest：解析 HTTP/1.1 请求报文
//
// HTTP 请求格式：
//   请求行：  GET /index.html HTTP/1.1\r\n
//   请求头：  Host: localhost\r\n
//             Connection: keep-alive\r\n
//   空行：    \r\n               ← 头部结束标志
//   请求体：  （POST 才有）
// ============================================================

enum class ParseState {
    REQUEST_LINE,   // 正在解析请求行
    HEADERS,        // 正在解析请求头
    BODY,           // 正在解析请求体
    DONE,           // 解析完成
    ERROR           // 格式错误
};

class HttpRequest {
public:
    HttpRequest() : state_(ParseState::REQUEST_LINE) {}

    // 重置，复用对象（keep-alive 长连接需要）
    void reset() {
        state_ = ParseState::REQUEST_LINE;
        method_.clear();
        path_.clear();
        version_.clear();
        headers_.clear();
        body_.clear();
    }

    // 解析原始报文字符串，返回是否解析成功
    bool parse(const std::string& raw) {
        std::istringstream stream(raw);
        std::string line;

        while (std::getline(stream, line)) {
            // 去掉行尾的 \r（HTTP 用 \r\n 换行）
            if (!line.empty() && line.back() == '\r')
                line.pop_back();

            switch (state_) {
                case ParseState::REQUEST_LINE:
                    if (!parseRequestLine(line)) {
                        state_ = ParseState::ERROR;
                        return false;
                    }
                    state_ = ParseState::HEADERS;
                    break;

                case ParseState::HEADERS:
                    if (line.empty()) {
                        // 遇到空行，头部解析结束
                        // 判断是否有 body（POST 请求 Content-Length > 0）
                        if (method_ == "POST" && headers_.count("Content-Length")) {
                            state_ = ParseState::BODY;
                        } else {
                            state_ = ParseState::DONE;
                        }
                    } else {
                        parseHeader(line);
                    }
                    break;

                case ParseState::BODY:
                    body_ += line;
                    state_ = ParseState::DONE;
                    break;

                default:
                    break;
            }
        }
        return state_ == ParseState::DONE;
    }

    // Getter：获取各字段
    const std::string& method()  const { return method_; }
    const std::string& path()    const { return path_; }
    const std::string& version() const { return version_; }
    const std::string& body()    const { return body_; }

    // 获取某个请求头的值，不存在返回空字符串
    std::string header(const std::string& key) const {
        auto it = headers_.find(key);
        return it != headers_.end() ? it->second : "";
    }

    bool isKeepAlive() const {
        // HTTP/1.1 默认 keep-alive，只有显式 close 才关闭。
        std::string conn = header("connection");
        if (conn.empty()) return version_ == "HTTP/1.1";
        return conn != "close";
    }

private:
    // 解析请求行："GET /index.html HTTP/1.1"
    bool parseRequestLine(const std::string& line) {
        std::istringstream ss(line);
        ss >> method_ >> path_ >> version_;
        return !method_.empty() && !path_.empty() && !version_.empty();
    }

    // 解析单个请求头："Host: localhost:8080"
    void parseHeader(const std::string& line) {
        size_t pos = line.find(": ");
        if (pos == std::string::npos) return;
        std::string key   = line.substr(0, pos);
        std::string value = line.substr(pos + 2);
        std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
        });
        headers_[key] = value;
    }

    ParseState state_;
    std::string method_;   // GET / POST
    std::string path_;     // /index.html
    std::string version_;  // HTTP/1.1
    std::string body_;
    std::unordered_map<std::string, std::string> headers_;
};
