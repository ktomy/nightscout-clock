#include "platform/WebServer.h"

#include <AsyncJson.h>
#include <ESPAsyncWebServer.h>

#include <cstring>
#include <memory>
#include <new>

#include "globals.h"
#include "utilities/Common.h"

namespace {
class Esp32Request : public WebRequest {
public:
    explicit Esp32Request(AsyncWebServerRequest* request) : request(request) {}

    HttpMethod method() override {
        switch (request->method()) {
            case HTTP_GET:
                return HttpMethod::GET;
            case HTTP_POST:
                return HttpMethod::POST;
            case HTTP_DELETE:
                return HttpMethod::DELETE;
            case HTTP_OPTIONS:
                return HttpMethod::OPTIONS;
            default:
                return HttpMethod::OTHER;
        }
    }
    string header(const char* name) override {
        const AsyncWebHeader* found = request->getHeader(name);
        return found != nullptr ? found->value().c_str() : "";
    }
    string parameter(const char* name) override {
        const AsyncWebParameter* found = request->getParam(name);
        return found != nullptr ? found->value().c_str() : "";
    }
    const void* id() override { return request; }

    using WebRequest::send;
    void send(WebResponse response) override {
        AsyncWebServerResponse* answer;
        if (response.file.data != nullptr) {
            answer = request->beginResponse(
                response.status, response.contentType.c_str(), response.file.data, response.file.size);
        } else if (response.body.empty()) {
            answer = request->beginResponse(response.status, response.contentType.c_str());
        } else {
            // Sent from the one copy there is, piece by piece: a body can be larger than what is left
            // of the memory.
            auto body = std::make_shared<string>(std::move(response.body));
            answer = request->beginResponse(
                response.contentType.c_str(), body->size(),
                [body](uint8_t* buffer, size_t space, size_t index) -> size_t {
                    size_t size = min(space, body->size() - index);
                    memcpy(buffer, body->data() + index, size);
                    return size;
                });
            answer->setCode(response.status);
        }
        for (auto header : response.headers) {
            answer->addHeader(header.first.c_str(), header.second.c_str());
        }
        request->send(answer);
    }

private:
    AsyncWebServerRequest* request;
};

// Runs a handler. Out of memory, the request fails instead of the clock.
void answer(AsyncWebServerRequest* request, WebServer::Handler handler) {
    try {
        Esp32Request wrapped(request);
        handler(wrapped);
    } catch (const std::bad_alloc&) {
        DEBUG_PRINTLN("Out of memory in a web request");
        request->send(503);
    }
}

void answerJson(AsyncWebServerRequest* request, WebServer::JsonHandler handler, JsonVariant json) {
    try {
        Esp32Request wrapped(request);
        handler(wrapped, json);
    } catch (const std::bad_alloc&) {
        DEBUG_PRINTLN("Out of memory in a web request");
        request->send(503);
    }
}

AsyncURIMatcher matcher(const char* path, RouteMatch match) {
    return match == RouteMatch::EXACT ? AsyncURIMatcher::exact(path) : AsyncURIMatcher(path);
}

WebRequestMethodComposite methodOf(HttpMethod method) {
    switch (method) {
        case HttpMethod::GET:
            return HTTP_GET;
        case HttpMethod::POST:
            return HTTP_POST;
        case HttpMethod::DELETE:
            return HTTP_DELETE;
        case HttpMethod::OPTIONS:
            return HTTP_OPTIONS;
        default:
            return HTTP_ANY;
    }
}

class Esp32WebServer : public WebServer {
public:
    explicit Esp32WebServer(uint16_t port) : server(port) {}

    void on(const char* path, HttpMethod method, Handler handler, RouteMatch match) override {
        server.on(matcher(path, match), methodOf(method), [handler](AsyncWebServerRequest* request) {
            answer(request, handler);
        });
    }
    void onJson(const char* path, JsonHandler handler, RouteMatch match) override {
        server.addHandler(new AsyncCallbackJsonWebHandler(
            matcher(path, match), [handler](AsyncWebServerRequest* request, JsonVariant& json) {
                answerJson(request, handler, json);
            }));
    }
    void onUpload(const char* path, UploadHandler upload, Handler done) override {
        server.on(
            AsyncURIMatcher::exact(path), HTTP_POST,
            [done](AsyncWebServerRequest* request) { answer(request, done); },
            [upload](
                AsyncWebServerRequest* request, const String&, size_t index, uint8_t* data,
                size_t length, bool final) {
                Esp32Request wrapped(request);
                upload(wrapped, index, data, length, final);
            });
    }
    void onNotFound(Handler handler) override {
        server.onNotFound([handler](AsyncWebServerRequest* request) { answer(request, handler); });
    }
    void addDefaultHeader(const char* name, const char* value) override {
        // They belong to the library, not to this server, and outlive it.
        for (const AsyncWebHeader& header : DefaultHeaders::Instance()) {
            if (header.name() == name) {
                return;
            }
        }
        DefaultHeaders::Instance().addHeader(name, value);
    }
    void begin() override { server.begin(); }
    void end() override { server.end(); }

private:
    AsyncWebServer server;
};
}  // namespace

std::unique_ptr<WebServer> WebServer::create(uint16_t port) {
    return std::unique_ptr<WebServer>(new Esp32WebServer(port));
}
