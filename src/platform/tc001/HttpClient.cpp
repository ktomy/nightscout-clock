#include "platform/HttpClient.h"

#include <HTTPClient.h>
#include <WiFiClientSecure.h>

#include <new>

#include "utilities/Url.h"

namespace {
// Collects what HTTPClient writes. It stops taking more when memory runs out, which ends the transfer.
class StringSink : public Stream {
public:
    explicit StringSink(std::string& target) : target(target) {}
    size_t write(uint8_t byte) override { return write(&byte, 1); }
    size_t write(const uint8_t* data, size_t size) override {
        try {
            target.append(reinterpret_cast<const char*>(data), size);
            return size;
        } catch (const std::bad_alloc&) {
            return 0;
        }
    }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }

private:
    std::string& target;
};

class Esp32HttpClient : public HttpClient, private ByteStream {
public:
    Esp32HttpClient() {
        secure.setInsecure();
        // The default handshake timeout is 120 s. A handshake that stalls blocks the main loop, so the
        // display, alarms and polling stop for that long; a normal one takes one or two seconds.
        secure.setHandshakeTimeout(15);
        // A response is read through Stream, which waits 1 s for each byte by default: the setTimeout
        // of WiFiClientSecure, which HTTPClient calls, sets only the connection's timeout. A pause of
        // over a second in a large response, seen a few times a day with CareLink, made the read fail.
        secure.Stream::setTimeout(5000);
    }

    bool begin(const std::string& address) override {
        http.end();
        Url url;
        if (!Url::parse(address, url)) {
            return false;
        }
        Url server = url;
        server.target.clear();
        const std::string origin = server.toString();
        // HTTPClient would reuse a connection to another port, or of the other kind.
        if (origin != currentOrigin) {
            close();
            currentOrigin = origin;
        }
        connection = url.https ? &secure : &plain;
        http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
        return http.begin(*connection, url.toString().c_str());
    }

    void addHeader(const std::string& name, const std::string& value) override {
        http.addHeader(name.c_str(), value.c_str());
    }
    void collectHeader(const char* name) override { http.collectHeaders(&name, 1); }
    void followRedirects() override { http.setFollowRedirects(HTTPC_FORCE_FOLLOW_REDIRECTS); }

    void setTimeout(uint32_t ms) override { http.setTimeout(ms); }
    void setReuse(bool newReuse) override {
        reuse = newReuse;
        http.setReuse(reuse && !http10);
    }
    void useHttp10(bool newHttp10) override {
        http10 = newHttp10;
        http.useHTTP10(http10);  // This also sets the reuse.
        http.setReuse(reuse && !http10);
    }

    int get() override { return http.GET(); }
    int post(const std::string& body) override {
        return http.POST(reinterpret_cast<uint8_t*>(const_cast<char*>(body.data())), body.size());
    }

    std::string header(const char* name) override { return http.header(name).c_str(); }
    int size() override { return http.getSize(); }
    std::string body() override {
        std::string text;
        if (http.getSize() > 0) {
            try {
                text.reserve(http.getSize());
            } catch (const std::bad_alloc&) {
                return text;
            }
        }
        StringSink sink(text);
        http.writeToStream(&sink);
        return text;
    }
    ByteStream& stream() override { return *this; }

    void end() override { http.end(); }
    void close() override {
        http.end();
        if (connection != nullptr) {
            connection->stop();
        }
    }
    bool isConnected() override { return connection != nullptr && connection->connected(); }

private:
    size_t readBytes(char* buffer, size_t length) override {
        return connection != nullptr ? connection->readBytes(buffer, length) : 0;
    }

    WiFiClientSecure secure;
    WiFiClient plain;
    WiFiClient* connection = nullptr;
    std::string currentOrigin;
    bool reuse = true;
    bool http10 = false;
    // Last, so it goes first: its destructor stops the connection it kept.
    HTTPClient http;
};
}  // namespace

std::unique_ptr<HttpClient> HttpClient::create() {
    return std::unique_ptr<HttpClient>(new Esp32HttpClient());
}
