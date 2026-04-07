#pragma once
#include <string>
#include <unordered_map>
#include <fstream>
#include <sstream>
#include <mutex>

// ============================================================
// HttpResponse：构造 HTTP/1.1 响应报文
//
// HTTP 响应格式：
//   状态行：  HTTP/1.1 200 OK\r\n
//   响应头：  Content-Type: text/html\r\n
//             Content-Length: 13\r\n
//   空行：    \r\n
//   响应体：  Hello, World!
// ============================================================

class HttpResponse
{
public:
    HttpResponse(int statusCode, const std::string &body,
                 const std::string &contentType = "text/html; charset=utf-8",
                 bool keepAlive = false)
        : statusCode_(statusCode), body_(body),
          contentType_(contentType), keepAlive_(keepAlive) {}

    // 把响应对象序列化成字符串，通过 write() 发给客户端
    std::string toString() const
    {
        std::ostringstream oss;

        // 状态行
        oss << "HTTP/1.1 " << statusCode_ << " "
            << statusMessage() << "\r\n";

        // 响应头
        oss << "Content-Type: " << contentType_ << "\r\n";
        oss << "Content-Length: " << body_.size() << "\r\n";
        oss << "Connection: " << (keepAlive_ ? "keep-alive" : "close") << "\r\n";

        // 空行（头部和 body 的分隔符）
        oss << "\r\n";

        // 响应体
        oss << body_;

        return oss.str();
    }

    // 静态工厂方法：从文件路径构造响应
    // resources/ 目录下存放 HTML/CSS/图片等静态文件
    static HttpResponse fromFile(const std::string &urlPath, bool keepAlive = false)
    {
        // URL 路径 → 本地文件路径
        std::string filePath = "resources" + urlPath;

        // 路径为 "/" 时默认返回 index.html
        if (urlPath == "/" || urlPath.empty())
            filePath = "resources/index.html";

        // 简单静态缓存：高并发场景避免每次请求读磁盘。
        static std::unordered_map<std::string, std::string> bodyCache;
        static std::unordered_map<std::string, std::string> typeCache;
        static std::mutex cacheMutex;

        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            auto itBody = bodyCache.find(filePath);
            if (itBody != bodyCache.end()) {
                return HttpResponse(200, itBody->second, typeCache[filePath], keepAlive);
            }
        }

        std::ifstream file(filePath, std::ios::binary);
        if (!file.is_open())
        {
            // 文件不存在，返回 404
            std::string body = "<html><body><h1>404 Not Found</h1></body></html>";
            return HttpResponse(404, body, "text/html", keepAlive);
        }

        // 读取文件全部内容
        std::string content((std::istreambuf_iterator<char>(file)),
                            std::istreambuf_iterator<char>());

        // 根据文件扩展名设置 Content-Type
        std::string contentType = guessContentType(filePath);
        {
            std::lock_guard<std::mutex> lock(cacheMutex);
            bodyCache[filePath] = content;
            typeCache[filePath] = contentType;
        }
        return HttpResponse(200, content, contentType, keepAlive);
    }

private:
    std::string statusMessage() const
    {
        static const std::unordered_map<int, std::string> msgs = {
            {200, "OK"},
            {301, "Moved Permanently"},
            {400, "Bad Request"},
            {403, "Forbidden"},
            {404, "Not Found"},
            {500, "Internal Server Error"},
        };
        auto it = msgs.find(statusCode_);
        return it != msgs.end() ? it->second : "Unknown";
    }

    // 辅助函数：判断字符串是否以指定后缀结尾
    static bool ends_with(const std::string &str, const std::string &suffix)
    {
        return str.size() >= suffix.size() &&
               str.compare(str.size() - suffix.size(), suffix.size(), suffix) == 0;
    }

    static std::string guessContentType(const std::string &path)
    {
        if (ends_with(path, ".html"))
            return "text/html; charset=utf-8";
        if (ends_with(path, ".css"))
            return "text/css";
        if (ends_with(path, ".js"))
            return "application/javascript";
        if (ends_with(path, ".jpg"))
            return "image/jpeg";
        if (ends_with(path, ".png"))
            return "image/png";
        return "text/plain";
    }

    int statusCode_;
    std::string body_;
    std::string contentType_;
    bool keepAlive_;
};
