#include "platform/tc002/Socket.h"

#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>

#include "utilities/Common.h"

static bool waitFor(int connection, short event, int timeoutMs) {
    pollfd wait = {connection, event, 0};
    int result;
    while ((result = poll(&wait, 1, timeoutMs)) < 0 && errno == EINTR) {
    }
    return result > 0;
}

bool Socket::waitToRead(int connection, int timeoutMs) { return waitFor(connection, POLLIN, timeoutMs); }
bool Socket::waitToWrite(int connection, int timeoutMs) {
    return waitFor(connection, POLLOUT, timeoutMs);
}

int Socket::connect(const string& host, uint16_t port, int timeoutMs) {
    addrinfo hints = {};
    hints.ai_family = AF_INET;
    hints.ai_socktype = SOCK_STREAM;
    addrinfo* addresses = nullptr;
    if (getaddrinfo(host.c_str(), to_string(port).c_str(), &hints, &addresses) != 0) {
        errno = EADDRNOTAVAIL;
        return -1;
    }
    int connection = -1;
    int failure = 0;
    for (const addrinfo* address = addresses; address != nullptr && connection < 0;
         address = address->ai_next) {
        connection = socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
        failure = ::connect(connection, address->ai_addr, address->ai_addrlen) == 0 ? 0 : errno;
        if (failure == EINPROGRESS) {
            socklen_t size = sizeof(failure);
            if (!waitToWrite(connection, timeoutMs) ||
                getsockopt(connection, SOL_SOCKET, SO_ERROR, &failure, &size) != 0) {
                failure = ETIMEDOUT;
            }
        }
        if (failure != 0) {
            close(connection);
            connection = -1;
        }
    }
    freeaddrinfo(addresses);
    errno = failure;
    if (connection >= 0) {
        const int yes = 1;
        setsockopt(connection, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof(yes));
    }
    return connection;
}

bool Socket::sendAll(int connection, const char* data, size_t size, int timeoutMs) {
    while (size > 0) {
        const ssize_t sent = send(connection, data, size, MSG_NOSIGNAL);
        if (sent > 0) {
            data += sent;
            size -= static_cast<size_t>(sent);
        } else if (errno != EAGAIN && errno != EINTR) {
            return false;
        } else if (!waitToWrite(connection, timeoutMs)) {
            return false;
        }
    }
    return true;
}

size_t Socket::receive(int connection, char* buffer, size_t size, int timeoutMs) {
    while (true) {
        const ssize_t got = recv(connection, buffer, size, MSG_DONTWAIT);
        if (got >= 0) {
            return static_cast<size_t>(got);
        }
        if ((errno != EAGAIN && errno != EINTR) || !waitToRead(connection, timeoutMs)) {
            return 0;
        }
    }
}

bool Socket::isClosed(int connection) {
    char byte;
    const ssize_t got = recv(connection, &byte, 1, MSG_PEEK | MSG_DONTWAIT);
    return got == 0 || (got < 0 && errno != EAGAIN && errno != EINTR);
}
