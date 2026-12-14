#include "platform/WebServer.h"

#include <netinet/in.h>
#include <strings.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <thread>

#include "globals.h"
#include "platform/tc002/Multipart.h"
#include "platform/tc002/Socket.h"

namespace {
constexpr int TIMEOUT_MS = 10000;
constexpr int MAX_CONNECTIONS = 24;
constexpr size_t MAX_HEAD = 16 * 1024;
constexpr size_t MAX_JSON = 16 * 1024;

using Headers = std::vector<std::pair<std::string, std::string>>;

const char* reasonOf(int status) {
    switch (status) {
        case 200:
            return "OK";
        case 202:
            return "Accepted";
        case 204:
            return "No Content";
        case 302:
            return "Found";
        case 304:
            return "Not Modified";
        case 400:
            return "Bad Request";
        case 401:
            return "Unauthorized";
        case 403:
            return "Forbidden";
        case 404:
            return "Not Found";
        case 409:
            return "Conflict";
        case 413:
            return "Payload Too Large";
        case 500:
            return "Internal Server Error";
        default:
            return "Status";
    }
}

HttpMethod methodOf(const std::string& name) {
    return name == "GET"       ? HttpMethod::GET
           : name == "POST"    ? HttpMethod::POST
           : name == "DELETE"  ? HttpMethod::DELETE
           : name == "OPTIONS" ? HttpMethod::OPTIONS
                               : HttpMethod::OTHER;
}

std::string decode(const std::string& text) {
    std::string decoded;
    for (size_t i = 0; i < text.size(); i++) {
        if (text[i] == '%' && i + 2 < text.size() && isxdigit(text[i + 1]) && isxdigit(text[i + 2])) {
            decoded += static_cast<char>(strtol(text.substr(i + 1, 2).c_str(), nullptr, 16));
            i += 2;
        } else {
            decoded += text[i] == '+' ? ' ' : text[i];
        }
    }
    return decoded;
}

// One connection, which takes one request.
class Request : public WebRequest {
public:
    Request(int connection, const Headers& defaultHeaders)
        : connection(connection), defaultHeaders(defaultHeaders) {}
    ~Request() override { close(connection); }

    // Reads the request up to its body.
    bool readHead() {
        size_t end;
        while ((end = received.find("\r\n\r\n")) == std::string::npos) {
            if (received.size() > MAX_HEAD || !receiveMore()) {
                return false;
            }
        }
        const std::string head = received.substr(0, end + 2);
        received.erase(0, end + 4);

        size_t lineEnd = head.find("\r\n");
        const std::string first = head.substr(0, lineEnd);
        const size_t space = first.find(' ');
        const size_t secondSpace = first.find(' ', space + 1);
        if (space == std::string::npos || secondSpace == std::string::npos) {
            return false;
        }
        methodName = first.substr(0, space);
        const std::string target = first.substr(space + 1, secondSpace - space - 1);
        const size_t mark = target.find('?');
        path = decode(target.substr(0, mark));
        query = mark != std::string::npos ? target.substr(mark + 1) : "";
        for (size_t at = lineEnd + 2; at < head.size(); at = lineEnd + 2) {
            lineEnd = head.find("\r\n", at);
            const std::string line = head.substr(at, lineEnd - at);
            const size_t colon = line.find(':');
            if (colon != std::string::npos) {
                const size_t value = line.find_first_not_of(" \t", colon + 1);
                headers.emplace_back(
                    line.substr(0, colon), value != std::string::npos ? line.substr(value) : "");
            }
        }
        bodyLeft = strtoul(header("Content-Length").c_str(), nullptr, 10);
        if (strcasecmp(header("Expect").c_str(), "100-continue") == 0) {
            const std::string go = "HTTP/1.1 100 Continue\r\n\r\n";
            Socket::sendAll(connection, go.data(), go.size(), TIMEOUT_MS);
        }
        return true;
    }
    size_t bodySize() const { return bodyLeft; }

    // The next bytes of the body; none at its end, or when the connection breaks.
    std::string readBody() {
        if (bodyLeft == 0 || (received.empty() && !receiveMore())) {
            return "";
        }
        std::string piece = received.substr(0, bodyLeft);
        received.erase(0, piece.size());
        bodyLeft -= piece.size();
        return piece;
    }

    const std::string& name() const { return methodName; }
    const std::string& pathOnly() const { return path; }
    bool isAnswered() const { return answered; }

    HttpMethod method() const override { return methodOf(methodName); }
    std::string header(const char* wanted) const override {
        for (const auto& header : headers) {
            if (strcasecmp(header.first.c_str(), wanted) == 0) {
                return header.second;
            }
        }
        return "";
    }
    std::string parameter(const char* wanted) const override {
        for (size_t at = 0; at < query.size();) {
            const size_t end = std::min(query.find('&', at), query.size());
            const std::string pair = query.substr(at, end - at);
            const size_t equals = std::min(pair.find('='), pair.size());
            if (decode(pair.substr(0, equals)) == wanted) {
                return equals < pair.size() ? decode(pair.substr(equals + 1)) : "";
            }
            at = end + 1;
        }
        return "";
    }
    const void* id() const override { return this; }

    using WebRequest::send;
    // Only keeps the answer, which goes out when the handler has returned, so that a slow connection
    // does not hold up the others.
    void send(WebResponse newResponse) override {
        response = std::move(newResponse);
        answered = true;
    }
    void sendAnswer() {
        const bool isFile = response.file.data != nullptr;
        const char* data =
            isFile ? reinterpret_cast<const char*>(response.file.data) : response.body.data();
        const size_t size = isFile ? response.file.size : response.body.size();
        std::string head =
            "HTTP/1.1 " + std::to_string(response.status) + " " + reasonOf(response.status) + "\r\n";
        if (!response.contentType.empty()) {
            head += "Content-Type: " + response.contentType + "\r\n";
        }
        if (response.status != 204 && response.status != 304) {
            head += "Content-Length: " + std::to_string(size) + "\r\n";
        }
        for (const Headers* all : {&defaultHeaders, static_cast<const Headers*>(&response.headers)}) {
            for (const auto& header : *all) {
                head += header.first + ": " + header.second + "\r\n";
            }
        }
        head += "Connection: close\r\n\r\n";
        if (Socket::sendAll(connection, head.data(), head.size(), TIMEOUT_MS) && methodName != "HEAD") {
            Socket::sendAll(connection, data, size, TIMEOUT_MS);
        }
        // Waits for the other side to have it all: closing at once, with unread bytes left, can make the
        // system throw the answer away.
        shutdown(connection, SHUT_WR);
        char rest[1024];
        for (int i = 0; i < 64 && Socket::receive(connection, rest, sizeof(rest), 1000) > 0; i++) {
        }
    }

private:
    bool receiveMore() {
        char piece[8192];
        const size_t size = Socket::receive(connection, piece, sizeof(piece), TIMEOUT_MS);
        received.append(piece, size);
        return size > 0;
    }

    const int connection;
    const Headers& defaultHeaders;
    std::string received;
    std::string methodName;
    std::string path;
    std::string query;
    Headers headers;
    size_t bodyLeft = 0;
    WebResponse response;
    bool answered = false;
};

class LinuxWebServer : public WebServer {
public:
    explicit LinuxWebServer(uint16_t port) : port(port) {}
    ~LinuxWebServer() override { end(); }

    void on(const char* path, HttpMethod method, Handler handler, RouteMatch match) override {
        Route route(path, match);
        route.method = method;
        route.handler = std::move(handler);
        add(std::move(route));
    }
    void onJson(const char* path, JsonHandler handler, RouteMatch match) override {
        Route route(path, match);
        route.jsonHandler = std::move(handler);
        add(std::move(route));
    }
    void onUpload(const char* path, UploadHandler upload, Handler done) override {
        Route route(path, RouteMatch::EXACT);
        route.method = HttpMethod::POST;
        route.handler = std::move(done);
        route.uploadHandler = std::move(upload);
        add(std::move(route));
    }
    void onNotFound(Handler handler) override {
        std::lock_guard<std::mutex> lock(mutex);
        notFound = std::move(handler);
    }
    void addDefaultHeader(const char* name, const char* value) override {
        std::lock_guard<std::mutex> lock(mutex);
        defaultHeaders.emplace_back(name, value);
    }

    void begin() override {
        listener = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        const int yes = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(port);
        if (bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)) != 0 ||
            listen(listener, 16) != 0) {
            DEBUG_PRINTF("The web server cannot use port %u: %s", port, strerror(errno));
            close(listener);
            listener = -1;
            return;
        }
        running = true;
        accepting = std::thread([this] { acceptConnections(); });
    }
    void end() override {
        running = false;
        if (accepting.joinable()) {
            accepting.join();
        }
        while (connections > 0) {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
        if (listener >= 0) {
            close(listener);
        }
        listener = -1;
    }

private:
    struct Route {
        std::string path;
        RouteMatch match;
        HttpMethod method = HttpMethod::GET;
        Handler handler;
        JsonHandler jsonHandler;
        UploadHandler uploadHandler;

        Route(const char* path, RouteMatch match) : path(path), match(match) {}

        bool takes(const Request& request) const {
            const std::string& wanted = request.pathOnly();
            const bool below = match == RouteMatch::WITH_SUBPATHS &&
                               wanted.compare(0, path.size() + 1, path + "/") == 0;
            if (wanted != path && !below) {
                return false;
            }
            if (!jsonHandler) {
                return request.method() == method ||
                       (method == HttpMethod::GET && request.name() == "HEAD");
            }
            const bool hasBody =
                request.name() == "POST" || request.name() == "PUT" || request.name() == "PATCH";
            return request.method() == HttpMethod::GET ||
                   (hasBody &&
                    strncasecmp(request.header("Content-Type").c_str(), "application/json", 16) == 0);
        }
    };

    void add(Route route) {
        std::lock_guard<std::mutex> lock(mutex);
        routes.push_back(std::make_shared<Route>(std::move(route)));
    }

    void acceptConnections() {
        while (running) {
            if (connections >= MAX_CONNECTIONS || !Socket::waitToRead(listener, 200)) {
                std::this_thread::sleep_for(std::chrono::milliseconds(connections > 0 ? 1 : 0));
                continue;
            }
            const int connection = accept4(listener, nullptr, nullptr, SOCK_NONBLOCK | SOCK_CLOEXEC);
            if (connection < 0) {
                continue;
            }
            connections++;
            std::thread([this, connection] {
                handle(connection);
                connections--;
            }).detach();
        }
    }

    std::shared_ptr<const Route> routeFor(const Request& request) {
        std::lock_guard<std::mutex> lock(mutex);
        for (const std::shared_ptr<Route>& route : routes) {
            if (route->takes(request)) {
                return route;
            }
        }
        return nullptr;
    }

    // Handlers run one at a time, as they expect.
    template <typename Call>
    void run(Call call) {
        std::lock_guard<std::mutex> lock(handlerMutex);
        call();
    }

    void handle(int connection) {
        Headers shared;
        {
            std::lock_guard<std::mutex> lock(mutex);
            shared = defaultHeaders;
        }
        Request request(connection, shared);
        if (!request.readHead()) {
            return;
        }
        const std::shared_ptr<const Route> route = routeFor(request);
        if (!route) {
            run([&] { notFound ? notFound(request) : request.send(404); });
        } else if (route->uploadHandler) {
            receiveUpload(*route, request);
        } else if (route->jsonHandler) {
            receiveJson(*route, request);
        } else {
            run([&] { route->handler(request); });
        }
        if (!request.isAnswered()) {
            request.send(500);
        }
        request.sendAnswer();
    }

    void receiveJson(const Route& route, Request& request) {
        JsonDocument doc;
        if (request.method() != HttpMethod::GET) {
            if (request.bodySize() > MAX_JSON) {
                request.send(413);
                return;
            }
            std::string body;
            std::string piece;
            while (!(piece = request.readBody()).empty()) {
                body += piece;
            }
            if (deserializeJson(doc, body) != DeserializationError::Ok) {
                request.send(400);
                return;
            }
        }
        run([&] { route.jsonHandler(request, doc.as<JsonVariant>()); });
    }

    void receiveUpload(const Route& route, Request& request) {
        Multipart parts(request.header("Content-Type"));
        size_t index = 0;
        const Multipart::Take take = [&](const uint8_t* data, size_t size, bool final) {
            run([&] { route.uploadHandler(request, index, data, size, final); });
            index += size;
        };
        std::string piece;
        while (!(piece = request.readBody()).empty()) {
            parts.add(piece, take);
        }
        run([&] { route.handler(request); });
    }

    const uint16_t port;
    std::mutex mutex;  // Guards the routes and default headers.
    std::vector<std::shared_ptr<Route>> routes;
    Headers defaultHeaders;
    Handler notFound;
    std::mutex handlerMutex;

    int listener = -1;
    std::atomic<bool> running{false};
    std::atomic<int> connections{0};
    std::thread accepting;
};
}  // namespace

std::unique_ptr<WebServer> WebServer::create(uint16_t port) {
    return std::unique_ptr<WebServer>(new LinuxWebServer(port));
}
