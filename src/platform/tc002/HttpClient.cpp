#include "platform/HttpClient.h"

#include <strings.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

#include "globals.h"
#include "platform/tc002/Socket.h"
#include "platform/tc002/Tls.h"
#include "utilities/Url.h"

namespace {
constexpr int CONNECT_TIMEOUT_MS = 5000;
// A handshake that stalls blocks the main loop, so the display, alarms and polling stop for that long.
constexpr int HANDSHAKE_TIMEOUT_MS = 15000;
constexpr int BODY_TIMEOUT_MS = 5000;
constexpr int MAX_REDIRECTS = 10;
constexpr size_t MAX_LINE = 16 * 1024;

constexpr int NOT_CONNECTED = -1;
constexpr int NO_ANSWER = -11;

using Header = std::pair<std::string, std::string>;

bool isSameName(const std::string& a, const std::string& b) {
    return strcasecmp(a.c_str(), b.c_str()) == 0;
}

// An open connection, encrypted or not, with what has arrived on it and was not read yet.
class Connection {
public:
    ~Connection() { close(); }

    bool open(const Url& url) {
        close();
        socket = Socket::connect(url.host, url.port, CONNECT_TIMEOUT_MS);
        encrypted = url.https;
        if (socket < 0) {
            DEBUG_PRINTF("No connection to %s: %s", url.host.c_str(), strerror(errno));
        } else if (encrypted && !tls.connect(socket, url.host, HANDSHAKE_TIMEOUT_MS)) {
            close();
        }
        return socket >= 0;
    }
    void close() {
        tls.close();
        if (socket >= 0) {
            ::close(socket);
        }
        socket = -1;
        start = end = 0;
    }
    bool isOpen() {
        return socket >= 0 && (start < end || !(encrypted ? tls.isClosed() : Socket::isClosed(socket)));
    }
    bool send(const std::string& data, int timeoutMs) {
        return socket >= 0 && (encrypted ? tls.sendAll(data.data(), data.size(), timeoutMs)
                                         : Socket::sendAll(socket, data.data(), data.size(), timeoutMs));
    }
    // Up to `size` bytes; 0 at the end or after `timeoutMs` without any.
    size_t read(char* target, size_t size, int timeoutMs) {
        if (start == end) {
            start = 0;
            end = socket < 0  ? 0
                  : encrypted ? tls.receive(buffer, sizeof(buffer), timeoutMs)
                              : Socket::receive(socket, buffer, sizeof(buffer), timeoutMs);
        }
        size = std::min(size, end - start);
        memcpy(target, buffer + start, size);
        start += size;
        return size;
    }
    // Without the line end.
    bool readLine(std::string& line, int timeoutMs) {
        line.clear();
        char c;
        while (line.size() < MAX_LINE && read(&c, 1, timeoutMs) == 1) {
            if (c == '\n') {
                if (!line.empty() && line.back() == '\r') {
                    line.pop_back();
                }
                return true;
            }
            line += c;
        }
        return false;
    }

private:
    int socket = -1;
    bool encrypted = false;
    Tls tls;
    char buffer[4096];
    size_t start = 0;
    size_t end = 0;
};

class LinuxHttpClient : public HttpClient, private ByteStream {
public:
    bool begin(const std::string& address) override {
        end();
        Url parsed;
        if (!Url::parse(address, parsed)) {
            return false;
        }
        url = parsed;
        headers.clear();
        collected.clear();
        redirects = false;
        return true;
    }
    void addHeader(const std::string& name, const std::string& value) override {
        headers.emplace_back(name, value);
    }
    void collectHeader(const char* name) override { collected.emplace_back(name, ""); }
    void followRedirects() override { redirects = true; }

    void setTimeout(uint32_t ms) override { timeoutMs = static_cast<int>(ms); }
    void setReuse(bool newReuse) override { reuse = newReuse; }
    void useHttp10(bool newHttp10) override { http10 = newHttp10; }

    int get() override { return request("GET", ""); }
    int post(const std::string& body) override { return request("POST", body); }

    std::string header(const char* name) override {
        for (const Header& header : collected) {
            if (isSameName(header.first, name)) {
                return header.second;
            }
        }
        return "";
    }
    int size() override { return contentLength; }
    std::string body() override {
        std::string text;
        char piece[4096];
        size_t size;
        while ((size = readBody(piece, sizeof(piece))) > 0) {
            text.append(piece, size);
        }
        return text;
    }
    ByteStream& stream() override { return *this; }

    void end() override {
        // What is left of the answer would be in front of the next one.
        if (answered && !(keepAlive && reuse && bodyDone)) {
            connection.close();
        }
        answered = false;
    }
    void close() override {
        answered = false;
        connection.close();
    }
    bool isConnected() override { return connection.isOpen(); }

private:
    int request(const char* method, const std::string& body) {
        std::string verb = method;
        std::string content = body;
        for (int i = 0; i <= MAX_REDIRECTS; i++) {
            const int status = exchange(verb, content);
            if (!redirects || status < 301 || status > 308 || location.empty()) {
                return status;
            }
            Url next = url;
            if (location[0] == '/' && location.compare(0, 2, "//") != 0) {
                next.target = location;
            } else if (!Url::parse(location, next)) {
                return status;
            }
            if (status == 303) {
                verb = "GET";
                content.clear();
            }
            // Reads what is left, as after a redirect the connection is often used again.
            this->body();
            end();
            url = next;
        }
        return NO_ANSWER;
    }

    // Sends the request and reads the answer up to its body.
    int exchange(const std::string& method, const std::string& content) {
        Url server = url;
        server.target.clear();
        const std::string origin = server.toString();
        if (origin != currentOrigin) {
            connection.close();
        }
        // The server can close a kept connection at any moment, also while the request is on its way.
        // Then there is no answer at all, and the request is sent once more.
        const bool kept = connection.isOpen();
        for (int attempt = kept ? 0 : 1; attempt < 2; attempt++) {
            if (attempt == 1 && !connection.open(url)) {
                return NOT_CONNECTED;
            }
            currentOrigin = origin;
            std::string line;
            if (connection.send(requestText(method, content), timeoutMs) &&
                connection.readLine(line, timeoutMs)) {
                return readAnswer(line);
            }
            connection.close();
        }
        return NO_ANSWER;
    }

    std::string requestText(const std::string& method, const std::string& content) const {
        const bool usualPort = url.port == (url.https ? 443 : 80);
        std::string text = method + " " + url.target + (http10 ? " HTTP/1.0" : " HTTP/1.1") +
                           "\r\nHost: " + url.host + (usualPort ? "" : ":" + std::to_string(url.port)) +
                           "\r\nConnection: " + (reuse && !http10 ? "keep-alive" : "close") + "\r\n";
        bool hasUserAgent = false;
        for (const Header& header : headers) {
            text += header.first + ": " + header.second + "\r\n";
            hasUserAgent = hasUserAgent || isSameName(header.first, "User-Agent");
        }
        if (!hasUserAgent) {
            text += "User-Agent: nightscout-clock\r\n";
        }
        if (method != "GET") {
            text += "Content-Length: " + std::to_string(content.size()) + "\r\n";
        }
        return text + "\r\n" + content;
    }

    int readAnswer(std::string line) {
        answered = true;
        while (true) {
            const size_t space = line.find(' ');
            const int status = space != std::string::npos ? atoi(line.c_str() + space) : 0;
            if (line.compare(0, 5, "HTTP/") != 0 || status < 100) {
                connection.close();
                return NO_ANSWER;
            }
            keepAlive = line.compare(0, 8, "HTTP/1.1") == 0 && !http10;
            if (!readHeaders()) {
                connection.close();
                return NO_ANSWER;
            }
            if (status >= 200) {
                if (status == 204 || status == 304) {
                    contentLength = 0;
                    chunked = false;
                }
                left = contentLength > 0 ? static_cast<size_t>(contentLength) : 0;
                bodyDone = !chunked && contentLength == 0;
                return status;
            }
            if (!connection.readLine(line, timeoutMs)) {  // 100: the answer itself follows.
                return NO_ANSWER;
            }
        }
    }

    bool readHeaders() {
        contentLength = -1;
        chunked = false;
        location.clear();
        for (Header& header : collected) {
            header.second.clear();
        }
        std::string line;
        while (connection.readLine(line, timeoutMs)) {
            if (line.empty()) {
                return true;
            }
            const size_t colon = line.find(':');
            if (colon == std::string::npos) {
                continue;
            }
            const std::string name = line.substr(0, colon);
            const size_t at = line.find_first_not_of(" \t", colon + 1);
            const std::string value = at != std::string::npos ? line.substr(at) : "";
            if (isSameName(name, "Content-Length")) {
                contentLength = atoi(value.c_str());
            } else if (isSameName(name, "Transfer-Encoding")) {
                chunked = strcasestr(value.c_str(), "chunked") != nullptr;
            } else if (isSameName(name, "Connection")) {
                keepAlive = strcasestr(value.c_str(), "close") == nullptr;
            } else if (isSameName(name, "Location")) {
                location = value;
            }
            for (Header& header : collected) {
                if (isSameName(header.first, name)) {
                    header.second += (header.second.empty() ? "" : ",") + value;
                }
            }
        }
        return false;
    }

    // The next bytes of the body, without the framing of chunks.
    size_t readBody(char* target, size_t size) {
        if (!answered || bodyDone) {
            return 0;
        }
        if (chunked && left == 0) {
            std::string line;
            if (!connection.readLine(line, BODY_TIMEOUT_MS)) {
                return 0;
            }
            left = strtoul(line.c_str(), nullptr, 16);
            if (left == 0) {
                while (connection.readLine(line, BODY_TIMEOUT_MS) && !line.empty()) {
                }
                bodyDone = true;
                return 0;
            }
        }
        const bool toTheEnd = !chunked && contentLength < 0;
        const size_t got =
            connection.read(target, toTheEnd ? size : std::min(size, left), BODY_TIMEOUT_MS);
        if (got == 0) {
            connection.close();  // It ended, or it broke.
            bodyDone = true;
            return 0;
        }
        if (!toTheEnd) {
            left -= got;
            if (left == 0) {
                std::string line;
                bodyDone = !chunked;
                if (chunked) {
                    connection.readLine(line, BODY_TIMEOUT_MS);
                }
            }
        }
        return got;
    }

    size_t readBytes(char* buffer, size_t length) override {
        size_t done = 0;
        while (done < length) {
            const size_t got = readBody(buffer + done, length - done);
            if (got == 0) {
                break;
            }
            done += got;
        }
        return done;
    }

    Connection connection;
    std::string currentOrigin;
    Url url;
    std::vector<Header> headers;
    std::vector<Header> collected;
    bool redirects = false;
    bool reuse = true;
    bool http10 = false;
    int timeoutMs = 5000;

    // The answer.
    bool answered = false;
    bool keepAlive = false;
    bool chunked = false;
    bool bodyDone = false;
    int contentLength = -1;
    size_t left = 0;  // of the body, or of the chunk
    std::string location;
};
}  // namespace

std::unique_ptr<HttpClient> HttpClient::create() {
    return std::unique_ptr<HttpClient>(new LinuxHttpClient());
}
