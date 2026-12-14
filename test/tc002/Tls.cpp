// The tests have no encrypted connections: they would need Mbed TLS and a server with a certificate.
#include "platform/tc002/Tls.h"

struct Tls::Session {};

Tls::Tls() = default;
Tls::~Tls() = default;
bool Tls::connect(int, const std::string&, int) { return false; }
bool Tls::sendAll(const char*, size_t, int) { return false; }
size_t Tls::receive(char*, size_t, int) { return 0; }
bool Tls::isClosed() { return true; }
void Tls::close() {}
