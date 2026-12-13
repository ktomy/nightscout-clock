#ifndef PLATFORM_HTTPCLIENT_H
#define PLATFORM_HTTPCLIENT_H

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>

namespace HttpStatus {
constexpr int OK = 200;
constexpr int BAD_REQUEST = 400;
constexpr int UNAUTHORIZED = 401;
constexpr int FORBIDDEN = 403;
constexpr int INTERNAL_SERVER_ERROR = 500;
}  // namespace HttpStatus

// The body of an answer as it arrives, for a parser: ArduinoJson reads from anything with these two
// functions.
class ByteStream {
public:
    virtual ~ByteStream() = default;
    // The next byte, or -1 at the end, or when nothing arrives for too long.
    virtual int read() {
        char c;
        return readBytes(&c, 1) == 1 ? static_cast<unsigned char>(c) : -1;
    }
    virtual size_t readBytes(char* buffer, size_t length) = 0;
};

// Requests over HTTP and HTTPS, one at a time: begin(), headers, get() or post(), the answer, end().
// The connection is kept for the next request to the same server unless setReuse(false). Certificates
// are not checked, so that a self-hosted server works.
//
// setReuse(), useHttp10() and setTimeout() stay as they are set; everything else belongs to one
// request.
class HttpClient {
public:
    static std::unique_ptr<HttpClient> create();
    virtual ~HttpClient() = default;

    // Closes the previous request if end() was not called.
    virtual bool begin(const std::string& url) = 0;
    virtual void addHeader(const std::string& name, const std::string& value) = 0;
    // Keeps this header of the answer for header().
    virtual void collectHeader(const char* name) = 0;
    virtual void followRedirects() = 0;

    // How long a pause in the answer may be.
    virtual void setTimeout(uint32_t ms) = 0;
    virtual void setReuse(bool reuse) = 0;
    // Asks for HTTP/1.0, whose answers never come in chunks, so that stream() is the plain body.
    virtual void useHttp10(bool http10) = 0;

    // The HTTP status, or a negative number when there was no answer.
    virtual int get() = 0;
    virtual int post(const std::string& body) = 0;

    virtual std::string header(const char* name) = 0;
    // -1 when the server does not say.
    virtual int size() = 0;
    // The whole body; cut short, or empty, when the connection breaks or memory runs out.
    virtual std::string body() = 0;
    virtual ByteStream& stream() = 0;

    virtual void end() = 0;
    // Ends the request and the connection, even one that would be kept.
    virtual void close() = 0;
    // Whether a kept connection is still open.
    virtual bool isConnected() = 0;
};

#endif
