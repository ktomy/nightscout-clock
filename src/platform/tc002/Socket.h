#ifndef TC002_SOCKET_H
#define TC002_SOCKET_H

#include <cstddef>
#include <cstdint>

#include "utilities/Common.h"

// Connections that do not wait longer than they are told to.
namespace Socket {
// The connection, or -1 with the reason in errno. It never blocks; the functions below wait.
int connect(const string& host, uint16_t port, int timeoutMs);
bool waitToRead(int connection, int timeoutMs);
bool waitToWrite(int connection, int timeoutMs);
// The timeout is for each pause.
bool sendAll(int connection, const char* data, size_t size, int timeoutMs);
// The number of bytes, or 0 at the end, after a failure, or when nothing arrives in time.
size_t receive(int connection, char* buffer, size_t size, int timeoutMs);
// Whether the other side has closed the connection or it is broken.
bool isClosed(int connection);
}  // namespace Socket

#endif
