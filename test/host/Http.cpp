// The network: the firmware's requests to servers, and the tests' requests to its web server.
#include <algorithm>
#include <new>
#include <stdexcept>

#include "Host.h"
#include "platform/HttpClient.h"
#include "utilities/Url.h"

namespace Host {
Internet internet;
}

using namespace Host;

std::string HttpCall::path() const {
    Url parsed;
    return Url::parse(url, parsed) ? parsed.target : "";
}

namespace {
class HostHttpClient : public HttpClient, private ByteStream {
public:
    ~HostHttpClient() override { disconnect(); }

    bool begin(const std::string& url) override {
        Url parsed;
        if (!Url::parse(url, parsed)) {
            return false;
        }
        Url server = parsed;
        server.target.clear();
        if (server.toString() != connectedServer) {
            disconnect();
        }
        wantedServer = server.toString();
        call = HttpCall{};
        call.url = parsed.toString();
        begun = true;
        collected.clear();
        answer = HttpAnswer{};
        return true;
    }
    void addHeader(const std::string& name, const std::string& value) override {
        requireBegun();
        call.headers[name] = value;
    }
    void collectHeader(const char* name) override { collected.push_back(name); }
    void followRedirects() override {
        requireBegun();
        call.follow = true;
    }
    void setTimeout(uint32_t) override {}
    void setReuse(bool newReuse) override { reuse = newReuse; }
    void useHttp10(bool newHttp10) override { http10 = newHttp10; }

    int get() override { return request("GET", ""); }
    int post(const std::string& body) override { return request("POST", body); }

    std::string header(const char* name) override {
        const bool kept = std::find(collected.begin(), collected.end(), name) != collected.end();
        const auto found = answer.headers.find(name);
        return kept && found != answer.headers.end() ? found->second : "";
    }
    int size() override { return static_cast<int>(answer.body.size()); }
    std::string body() override {
        failIfOutOfMemory();
        return std::string(answer.body, std::min(position, answer.body.size()));
    }
    ByteStream& stream() override { return *this; }

    void end() override {
        begun = false;
        if (!reuse || http10) {
            disconnect();
        }
    }
    void close() override {
        begun = false;
        disconnect();
    }
    bool isConnected() override { return !connectedServer.empty(); }

private:
    size_t readBytes(char* buffer, size_t length) override {
        failIfOutOfMemory();
        const size_t size = std::min(length, answer.body.size() - position);
        answer.body.copy(buffer, size, position);
        position += size;
        return size;
    }

    void requireBegun() const {
        if (!begun) {
            throw std::logic_error("HttpClient used without begin()");
        }
    }
    void failIfOutOfMemory() const {
        if (answer.outOfMemory) {
            throw std::bad_alloc();
        }
    }
    void disconnect() {
        if (!connectedServer.empty()) {
            connectedServer.clear();
            internet.openConnections--;
        }
    }

    int request(const char* method, const std::string& body) {
        requireBegun();
        call.method = method;
        call.body = body;
        call.http10 = http10;
        call.keptConnection = !connectedServer.empty();
        internet.calls.push_back(call);
        advance(internet.requestMs);
        position = 0;
        answer = internet.answer ? internet.answer(call) : HttpAnswer{-1, "", {}, false};
        if (answer.status < 0) {
            disconnect();
        } else if (connectedServer.empty()) {
            connectedServer = wantedServer;
            internet.connectionsOpened++;
            internet.openConnections++;
        }
        return answer.status;
    }

    HttpCall call;
    HttpAnswer answer;
    size_t position = 0;
    bool begun = false;
    bool reuse = true;
    bool http10 = false;
    std::vector<std::string> collected;
    std::string wantedServer;
    std::string connectedServer;
};

struct Route {
    std::string path;
    RouteMatch match;
    bool json = false;
    HttpMethod method = HttpMethod::OTHER;
    WebServer::Handler handler;
    WebServer::JsonHandler jsonHandler;
    WebServer::UploadHandler uploadHandler;

    bool takes(const std::string& requested) const {
        return requested == path ||
               (match == RouteMatch::WITH_SUBPATHS && requested.rfind(path + "/", 0) == 0);
    }
};

class HostWebServer;
HostWebServer* runningServer = nullptr;

class HostWebServer : public WebServer {
public:
    ~HostWebServer() override { end(); }
    void on(const char* path, HttpMethod method, Handler handler, RouteMatch match) override {
        Route route;
        route.path = path;
        route.match = match;
        route.method = method;
        route.handler = std::move(handler);
        routes.push_back(route);
    }
    void onJson(const char* path, JsonHandler handler, RouteMatch match) override {
        Route route;
        route.path = path;
        route.match = match;
        route.json = true;
        route.jsonHandler = std::move(handler);
        routes.push_back(route);
    }
    void onUpload(const char* path, UploadHandler upload, Handler done) override {
        Route route;
        route.path = path;
        route.match = RouteMatch::EXACT;
        route.method = HttpMethod::POST;
        route.handler = std::move(done);
        route.uploadHandler = std::move(upload);
        routes.push_back(route);
    }
    void onNotFound(Handler handler) override { notFound = std::move(handler); }
    void addDefaultHeader(const char* name, const char* value) override { defaultHeaders[name] = value; }
    void begin() override {
        if (runningServer != nullptr && runningServer != this) {
            throw std::logic_error("two web servers at once");
        }
        runningServer = this;
    }
    void end() override {
        if (runningServer == this) {
            runningServer = nullptr;
        }
    }

    std::vector<Route> routes;
    Handler notFound;
    std::map<std::string, std::string> defaultHeaders;
};

class HostWebRequest : public WebRequest {
public:
    HostWebRequest(
        HttpMethod method, const std::string& query, const std::map<std::string, std::string>& headers)
        : requestMethod(method), query(query), headers(headers) {}

    HttpMethod method() const override { return requestMethod; }
    std::string header(const char* name) const override {
        const auto found = headers.find(name);
        return found != headers.end() ? found->second : "";
    }
    std::string parameter(const char* name) const override {
        const std::string wanted = std::string("&") + name + "=";
        const std::string all = "&" + query;
        const size_t start = all.find(wanted);
        if (start == std::string::npos) {
            return "";
        }
        const size_t value = start + wanted.size();
        return all.substr(value, all.find('&', value) - value);
    }
    const void* id() const override { return this; }
    using WebRequest::send;
    void send(WebResponse response) override {
        if (answered) {
            throw std::logic_error("a request was answered twice");
        }
        answered = true;
        answer.status = response.status;
        answer.type = response.contentType;
        answer.body =
            response.file.data != nullptr
                ? std::string(reinterpret_cast<const char*>(response.file.data), response.file.size)
                : response.body;
        for (const auto& header : response.headers) {
            answer.headers[header.first] = header.second;
        }
    }

    bool answered = false;
    WebAnswer answer;

private:
    HttpMethod requestMethod;
    std::string query;
    std::map<std::string, std::string> headers;
};

HostWebServer& server() {
    if (runningServer == nullptr) {
        throw std::logic_error("the web server does not run");
    }
    return *runningServer;
}

WebAnswer finish(HostWebRequest& request) {
    if (!request.answered) {
        throw std::logic_error("a request was not answered");
    }
    WebAnswer answer = request.answer;
    answer.headers.insert(server().defaultHeaders.begin(), server().defaultHeaders.end());
    return answer;
}
}  // namespace

std::unique_ptr<HttpClient> HttpClient::create() { return std::make_unique<HostHttpClient>(); }
std::unique_ptr<WebServer> WebServer::create(uint16_t) { return std::make_unique<HostWebServer>(); }

bool Host::webServerRuns() { return runningServer != nullptr; }

WebAnswer Host::web(
    HttpMethod method, const std::string& pathAndQuery, const std::string& body,
    std::map<std::string, std::string> headers) {
    if (!body.empty()) {
        headers.emplace("Content-Type", "application/json");
    }
    const size_t mark = pathAndQuery.find('?');
    const std::string path = pathAndQuery.substr(0, mark);
    HostWebRequest request(
        method, mark == std::string::npos ? "" : pathAndQuery.substr(mark + 1), headers);

    for (const Route& route : server().routes) {
        if (!route.takes(path)) {
            continue;
        }
        if (!route.json) {
            if (route.method != method) {
                continue;
            }
            route.handler(request);
            return finish(request);
        }
        if (method == HttpMethod::GET) {
            route.jsonHandler(request, JsonVariant());
            return finish(request);
        }
        if (method != HttpMethod::POST || headers["Content-Type"] != "application/json") {
            continue;
        }
        JsonDocument doc;
        if (body.size() > 16384) {
            request.send(413);
        } else if (deserializeJson(doc, body) != DeserializationError::Ok) {
            request.send(400);
        } else {
            route.jsonHandler(request, doc.as<JsonVariant>());
        }
        return finish(request);
    }
    server().notFound(request);
    return finish(request);
}

WebAnswer Host::get(const std::string& path, std::map<std::string, std::string> headers) {
    return web(HttpMethod::GET, path, "", std::move(headers));
}

WebAnswer Host::post(
    const std::string& path, const std::string& json, std::map<std::string, std::string> headers) {
    return web(HttpMethod::POST, path, json, std::move(headers));
}

WebAnswer Host::upload(
    const std::string& path, const std::string& file, long sentSize,
    const std::function<void()>& betweenPieces) {
    constexpr size_t PIECE = 1460;
    std::map<std::string, std::string> headers;
    if (sentSize >= 0) {
        headers["X-Update-Size"] = std::to_string(sentSize);
    }
    HostWebRequest request(HttpMethod::POST, "", headers);
    for (const Route& route : server().routes) {
        if (!route.uploadHandler || route.path != path) {
            continue;
        }
        for (size_t i = 0; i == 0 || i < file.size(); i += PIECE) {
            if (i > 0 && betweenPieces) {
                betweenPieces();
            }
            const size_t size = std::min(PIECE, file.size() - i);
            route.uploadHandler(
                request, i, reinterpret_cast<const uint8_t*>(file.data()) + i, size,
                i + size >= file.size());
        }
        route.handler(request);
        return finish(request);
    }
    throw std::logic_error("no route takes an upload to " + path);
}
