#ifndef PLATFORM_WEBSERVER_H
#define PLATFORM_WEBSERVER_H

#include <ArduinoJson.h>

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "EmbeddedFiles.h"

enum class HttpMethod { GET, POST, DELETE, OPTIONS, OTHER };

struct WebResponse {
    int status = 200;
    std::string contentType;
    std::string body;
    // Sent in place of `body` when it has data. It has to stay where it is, as embedded files do.
    EmbeddedFile file{nullptr, 0};
    std::vector<std::pair<std::string, std::string>> headers;

    void addHeader(const std::string& name, const std::string& value) {
        headers.emplace_back(name, value);
    }
};

// A request to answer. Each is answered exactly once, in its handler.
class WebRequest {
public:
    virtual ~WebRequest() = default;
    virtual HttpMethod method() const = 0;
    // Empty when the request has no such header or query parameter.
    virtual std::string header(const char* name) const = 0;
    virtual std::string parameter(const char* name) const = 0;
    // The same for every piece of one upload and its end.
    virtual const void* id() const = 0;

    virtual void send(WebResponse response) = 0;
    void send(int status, const char* contentType = "", std::string body = "") {
        WebResponse response;
        response.status = status;
        response.contentType = contentType;
        response.body = std::move(body);
        send(std::move(response));
    }
    void redirect(const char* location) {
        WebResponse response;
        response.status = 302;
        response.addHeader("Location", location);
        send(std::move(response));
    }
};

// What a route takes: the path alone, or also everything below it ("/api/face" and "/api/face/next").
enum class RouteMatch { EXACT, WITH_SUBPATHS };

// The clock's web server. Handlers can run in another task than the main loop. The first route that
// takes a request gets it.
class WebServer {
public:
    using Handler = std::function<void(WebRequest&)>;
    using JsonHandler = std::function<void(WebRequest&, JsonVariant)>;
    // A piece of an uploaded file; `index` is its position, and `final` marks the last one.
    using UploadHandler =
        std::function<void(WebRequest&, size_t index, const uint8_t* data, size_t size, bool final)>;

    virtual ~WebServer() = default;
    virtual void on(const char* path, HttpMethod method, Handler handler, RouteMatch match) = 0;
    // A POST (or PUT or PATCH) with a JSON body and content type; or a GET, with a null JSON value. A
    // body that is missing or not JSON is answered with 400, and one over 16 KB with 413.
    virtual void onJson(const char* path, JsonHandler handler, RouteMatch match) = 0;
    // A file posted as multipart/form-data. `done` answers the request once it has all arrived.
    virtual void onUpload(const char* path, UploadHandler upload, Handler done) = 0;
    virtual void onNotFound(Handler handler) = 0;
    // Added to every answer.
    virtual void addDefaultHeader(const char* name, const char* value) = 0;
    virtual void begin() = 0;
    virtual void end() = 0;

    static std::unique_ptr<WebServer> create(uint16_t port);
};

#endif
