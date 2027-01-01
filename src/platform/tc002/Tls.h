#ifndef TC002_TLS_H
#define TC002_TLS_H

#include <cstddef>
#include <memory>

#include "utilities/Common.h"

// An encrypted connection over a socket that does not block, with Mbed TLS. The OpenSSL in the clock's
// system was built without what today's servers ask for. Certificates are not checked (HttpClient.h).
class Tls {
public:
    Tls();
    ~Tls();

    // The socket stays the caller's.
    bool connect(int socket, const string& host, int timeoutMs);
    bool sendAll(const char* data, size_t size, int timeoutMs);
    // As Socket::receive().
    size_t receive(char* buffer, size_t size, int timeoutMs);
    // Whether the other side has ended the connection.
    bool isClosed();
    void close();

private:
    struct Session;
    // Waits for what Mbed TLS needs before it can go on after this result; false when it cannot.
    bool waitFor(int result, int timeoutMs) const;

    std::unique_ptr<Session> session;
    int connection = -1;
};

#endif
