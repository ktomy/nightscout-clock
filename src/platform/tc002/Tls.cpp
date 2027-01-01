#include "platform/tc002/Tls.h"

#include <mbedtls/ssl.h>
#include <psa/crypto.h>
#include <sys/socket.h>

#include <cerrno>
#include <chrono>

#include "globals.h"
#include "platform/System.h"
#include "platform/tc002/Socket.h"
#include "utilities/Common.h"

static int sendBytes(void* connection, const unsigned char* data, size_t size) {
    ssize_t sent = send(*static_cast<int*>(connection), data, size, MSG_NOSIGNAL | MSG_DONTWAIT);
    return sent >= 0         ? static_cast<int>(sent)
           : errno == EAGAIN ? MBEDTLS_ERR_SSL_WANT_WRITE
           : errno == EINTR  ? MBEDTLS_ERR_SSL_WANT_WRITE
                             : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int receiveBytes(void* connection, unsigned char* buffer, size_t size) {
    ssize_t got = recv(*static_cast<int*>(connection), buffer, size, MSG_DONTWAIT);
    return got >= 0          ? static_cast<int>(got)
           : errno == EAGAIN ? MBEDTLS_ERR_SSL_WANT_READ
           : errno == EINTR  ? MBEDTLS_ERR_SSL_WANT_READ
                             : MBEDTLS_ERR_SSL_INTERNAL_ERROR;
}

static int random(void*, unsigned char* data, size_t size) {
    System::fillRandom(data, size);
    return 0;
}

static mbedtls_ssl_config* makeConfiguration() {
    static mbedtls_ssl_config config;
    psa_crypto_init();
    mbedtls_ssl_config_init(&config);
    mbedtls_ssl_config_defaults(
        &config, MBEDTLS_SSL_IS_CLIENT, MBEDTLS_SSL_TRANSPORT_STREAM, MBEDTLS_SSL_PRESET_DEFAULT);
    mbedtls_ssl_conf_authmode(&config, MBEDTLS_SSL_VERIFY_NONE);
    mbedtls_ssl_conf_rng(&config, random, nullptr);
    return &config;
}

// The settings that all connections share, made by the first one, also when two start at once.
static const mbedtls_ssl_config* configuration() {
    static const mbedtls_ssl_config* const shared = makeConfiguration();
    return shared;
}

// In TLS 1.3 the server can send a ticket for a later connection at any time, between the data.
static bool isTicket(int result) { return result == MBEDTLS_ERR_SSL_RECEIVED_NEW_SESSION_TICKET; }

struct Tls::Session {
    mbedtls_ssl_context context;

    Session() { mbedtls_ssl_init(&context); }
    ~Session() { mbedtls_ssl_free(&context); }
};

Tls::Tls() = default;
Tls::~Tls() { close(); }

bool Tls::waitFor(int result, int timeoutMs) {
    if (result == MBEDTLS_ERR_SSL_WANT_READ) {
        return Socket::waitToRead(connection, timeoutMs);
    }
    return result == MBEDTLS_ERR_SSL_WANT_WRITE && Socket::waitToWrite(connection, timeoutMs);
}

bool Tls::connect(int socket, string host, int timeoutMs) {
    close();
    connection = socket;
    session = std::make_unique<Session>();
    mbedtls_ssl_context* context = &session->context;
    int result = mbedtls_ssl_setup(context, configuration());
    if (result == 0) {
        // Servers with several names choose their certificate by it.
        result = mbedtls_ssl_set_hostname(context, host.c_str());
    }
    mbedtls_ssl_set_bio(context, &connection, sendBytes, receiveBytes, nullptr);

    auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeoutMs);
    while (result == 0 && (result = mbedtls_ssl_handshake(context)) != 0) {
        auto left = std::chrono::duration_cast<std::chrono::milliseconds>(
            until - std::chrono::steady_clock::now());
        if (left.count() <= 0 || !waitFor(result, static_cast<int>(left.count()))) {
            break;
        }
        result = 0;
    }
    if (result != 0) {
        DEBUG_PRINTF(
            "No encrypted connection to %s: -0x%04x", host.c_str(), static_cast<unsigned int>(-result));
        close();
    }
    return result == 0;
}

bool Tls::sendAll(const char* data, size_t size, int timeoutMs) {
    while (session && size > 0) {
        int sent =
            mbedtls_ssl_write(&session->context, reinterpret_cast<const unsigned char*>(data), size);
        if (sent > 0) {
            data += sent;
            size -= static_cast<size_t>(sent);
        } else if (!waitFor(sent, timeoutMs)) {
            return false;
        }
    }
    return session != nullptr;
}

size_t Tls::receive(char* buffer, size_t size, int timeoutMs) {
    while (session) {
        int got = mbedtls_ssl_read(&session->context, reinterpret_cast<unsigned char*>(buffer), size);
        if (got > 0) {
            return static_cast<size_t>(got);
        }
        if (!isTicket(got) && !waitFor(got, timeoutMs)) {
            break;
        }
    }
    return 0;
}

bool Tls::isClosed() {
    // Reads nothing, but takes in a message that says so.
    int result = MBEDTLS_ERR_SSL_WANT_READ;
    do {
        result = session ? mbedtls_ssl_read(&session->context, nullptr, 0) : 0;
    } while (session && isTicket(result));
    return session == nullptr || (result < 0 && result != MBEDTLS_ERR_SSL_WANT_READ);
}

void Tls::close() {
    if (session) {
        mbedtls_ssl_close_notify(&session->context);
    }
    session.reset();
}
