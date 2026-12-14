// The HTTP client and the web server of the TC002, talking to each other and to a server that answers
// with prepared text.
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <thread>

#include "Test.h"
#include "platform/HttpClient.h"
#include "platform/WebServer.h"
#include "platform/tc002/Multipart.h"
#include "platform/tc002/Socket.h"

namespace {
constexpr uint16_t PORT = 18099;
const std::string ADDRESS = "http://127.0.0.1:" + std::to_string(PORT);

// Answers each connection with the next of these texts after a request, and closes it after that when
// the text says so.
class PreparedServer {
public:
    explicit PreparedServer(std::vector<std::vector<std::string>> connections) {
        listener = socket(AF_INET, SOCK_STREAM, 0);
        const int yes = 1;
        setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
        sockaddr_in address = {};
        address.sin_family = AF_INET;
        address.sin_port = htons(PORT);
        CHECK_EQUAL(bind(listener, reinterpret_cast<sockaddr*>(&address), sizeof(address)), 0);
        listen(listener, 4);
        thread = std::thread([this, connections] {
            for (const auto& answers : connections) {
                const int connection = accept(listener, nullptr, nullptr);
                accepted++;
                for (const std::string& answer : answers) {
                    std::string request;
                    char piece[2048];
                    while (request.find("\r\n\r\n") == std::string::npos) {
                        const ssize_t size = recv(connection, piece, sizeof(piece), 0);
                        if (size <= 0) {
                            break;
                        }
                        request.append(piece, static_cast<size_t>(size));
                    }
                    requests.push_back(request);
                    // In small pieces, as a network can deliver it.
                    for (size_t at = 0; at < answer.size(); at += 7) {
                        Socket::sendAll(
                            connection, answer.data() + at, std::min<size_t>(7, answer.size() - at),
                            1000);
                    }
                }
                close(connection);
            }
        });
    }
    ~PreparedServer() { finish(); }
    void finish() {
        if (thread.joinable()) {
            thread.join();
            close(listener);
        }
    }

    std::vector<std::string> requests;
    std::atomic<int> accepted{0};

private:
    int listener;
    std::thread thread;
};

std::string send(const std::string& request) {
    const int connection = Socket::connect("127.0.0.1", PORT, 1000);
    Socket::sendAll(connection, request.data(), request.size(), 1000);
    std::string answer;
    char piece[1024];
    size_t size;
    while ((size = Socket::receive(connection, piece, sizeof(piece), 2000)) > 0) {
        answer.append(piece, size);
    }
    close(connection);
    return answer;
}
}  // namespace

TEST(keepsAConnection) {
    PreparedServer server(
        {{"HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-Kind: a\r\n\r\nfirst",
          "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nsec\r\n3;x=y\r\nond\r\n0\r\n\r\n",
          "HTTP/1.1 404 Not Found\r\nContent-Length: 0\r\n\r\n"}});
    auto client = HttpClient::create();
    CHECK(client->begin(ADDRESS + "/one?a=b"));
    client->addHeader("User-Agent", "test");
    client->collectHeader("x-kind");
    CHECK_EQUAL(client->get(), 200);
    CHECK_EQUAL(client->size(), 5);
    CHECK_EQUAL(client->body(), "first");
    CHECK_EQUAL(client->header("X-Kind"), "a");
    client->end();
    CHECK(client->isConnected());

    CHECK(client->begin(ADDRESS + "/two"));
    CHECK_EQUAL(client->post("{}"), 200);
    CHECK_EQUAL(client->size(), -1);
    char text[16] = {};
    CHECK_EQUAL(client->stream().readBytes(text, sizeof(text)), 6U);
    CHECK_EQUAL(std::string(text), "second");
    client->end();

    CHECK(client->begin(ADDRESS + "/three"));
    CHECK_EQUAL(client->get(), 404);
    client->close();
    CHECK(!client->isConnected());
    server.finish();
    CHECK_EQUAL(server.accepted.load(), 1);
    CHECK_CONTAINS(server.requests[0], "GET /one?a=b HTTP/1.1\r\nHost: 127.0.0.1:18099\r\n");
    CHECK_CONTAINS(server.requests[0], "User-Agent: test\r\n");
    CHECK_CONTAINS(server.requests[1], "POST /two HTTP/1.1\r\n");
    CHECK_CONTAINS(server.requests[1], "Content-Length: 2\r\n\r\n{}");
}

TEST(sendsARequestAgainWhenTheKeptConnectionWasClosed) {
    PreparedServer server(
        {{"HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\n1"},
         {"HTTP/1.1 200 OK\r\nContent-Length: 1\r\n\r\n2"}});
    auto client = HttpClient::create();
    for (const char* expected : {"1", "2"}) {
        CHECK(client->begin(ADDRESS + "/"));
        CHECK_EQUAL(client->get(), 200);
        CHECK_EQUAL(client->body(), expected);
        client->end();
    }
}

TEST(followsRedirects) {
    PreparedServer server(
        {{"HTTP/1.1 302 Found\r\nLocation: /next\r\nContent-Length: 4\r\n\r\nmove",
          "HTTP/1.0 200 OK\r\n\r\nto the end"}});
    auto client = HttpClient::create();
    CHECK(client->begin(ADDRESS + "/"));
    client->followRedirects();
    CHECK_EQUAL(client->get(), 200);
    CHECK_EQUAL(client->body(), "to the end");
    client->end();
    server.finish();
    CHECK_CONTAINS(server.requests[1], "GET /next ");
}

TEST(reportsThatThereIsNoAnswer) {
    auto client = HttpClient::create();
    CHECK(!client->begin("not an address"));
    CHECK(client->begin(ADDRESS + "/"));
    CHECK(client->get() < 0);

    PreparedServer server({{""}});
    CHECK(client->begin(ADDRESS + "/"));
    CHECK(client->get() < 0);
}

TEST(servesPagesAndSettings) {
    auto server = WebServer::create(PORT);
    server->addDefaultHeader("X-Default", "yes");
    server->on(
        "/page", HttpMethod::GET,
        [](WebRequest& request) {
            WebResponse response;
            response.contentType = "text/html";
            response.body = request.parameter("name") + "|" + request.header("cookie");
            response.addHeader("X-Own", "1");
            request.send(std::move(response));
        },
        RouteMatch::EXACT);
    server->onJson(
        "/api/face",
        [](WebRequest& request, JsonVariant json) {
            request.send(200, "text/plain", json.isNull() ? "none" : json["id"].as<std::string>());
        },
        RouteMatch::WITH_SUBPATHS);
    server->onNotFound([](WebRequest& request) { request.redirect("/page"); });
    server->begin();

    const std::string page = send("GET /page?name=a%20b+c&x HTTP/1.1\r\nCookie: k=v\r\n\r\n");
    CHECK_CONTAINS(page, "HTTP/1.1 200 OK\r\nContent-Type: text/html\r\nContent-Length: 9\r\n");
    CHECK_CONTAINS(page, "X-Default: yes\r\n");
    CHECK_CONTAINS(page, "X-Own: 1\r\n");
    CHECK_CONTAINS(page, "\r\n\r\na b c|k=v");
    CHECK_CONTAINS(send("POST /page HTTP/1.1\r\n\r\n"), "302 Found\r\n");
    CHECK_CONTAINS(send("GET /pages HTTP/1.1\r\n\r\n"), "Location: /page\r\n");

    const std::string json = "Content-Type: application/json; charset=utf-8\r\nContent-Length: ";
    CHECK_CONTAINS(send("GET /api/face/next HTTP/1.1\r\n\r\n"), "\r\n\r\nnone");
    CHECK_CONTAINS(send("POST /api/face HTTP/1.1\r\n" + json + "10\r\n\r\n{\"id\":\"x\"}"), "\r\n\r\nx");
    CHECK_CONTAINS(send("POST /api/face HTTP/1.1\r\n" + json + "3\r\n\r\n{\"i"), " 400 ");
    CHECK_CONTAINS(send("POST /api/face HTTP/1.1\r\n" + json + "99999\r\n\r\n"), " 413 ");
    server->end();
}

TEST(receivesAFile) {
    std::string received;
    int finals = 0;
    auto server = WebServer::create(PORT);
    server->onUpload(
        "/upload",
        [&](WebRequest& request, size_t index, const uint8_t* data, size_t size, bool final) {
            CHECK_EQUAL(index, received.size());
            received.append(reinterpret_cast<const char*>(data), size);
            finals += final ? 1 : 0;
        },
        [&](WebRequest& request) { request.send(200, "text/plain", std::to_string(received.size())); });
    server->begin();

    // With what looks like the start of a boundary in it.
    std::string file;
    for (int i = 0; i < 100000; i++) {
        file += static_cast<char>(i * 7);
        file += i % 1000 == 0 ? "\r\n--bound\r\n--" : "";
    }
    const std::string body =
        "--boundary\r\nContent-Disposition: form-data; name=\"x\"\r\n\r\nnot a file\r\n"
        "--boundary\r\nContent-Disposition: form-data; name=\"f\"; filename=\"f.bin\"\r\n\r\n" +
        file + "\r\n--boundary--\r\n";
    const std::string answer = send(
        "POST /upload HTTP/1.1\r\nContent-Type: multipart/form-data; boundary=boundary\r\n"
        "Content-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body);
    CHECK_CONTAINS(answer, "\r\n\r\n" + std::to_string(file.size()));
    CHECK(received == file);
    CHECK_EQUAL(finals, 1);
    server->end();
}

TEST(takesAFileInPiecesOfAnySize) {
    const std::string body =
        "--b\r\nContent-Disposition: form-data; name=\"f\"; filename=\"f\"\r\n\r\nthe file\r\n--b--\r\n";
    for (size_t size = 1; size <= body.size(); size++) {
        Multipart parts("multipart/form-data; boundary=\"b\"");
        std::string received;
        int finals = 0;
        for (size_t at = 0; at < body.size(); at += size) {
            parts.add(body.substr(at, size), [&](const uint8_t* data, size_t length, bool final) {
                received.append(reinterpret_cast<const char*>(data), length);
                finals += final ? 1 : 0;
            });
        }
        CHECK_EQUAL(received, "the file");
        CHECK_EQUAL(finals, 1);
    }
}
