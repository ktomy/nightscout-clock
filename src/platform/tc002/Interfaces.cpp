#include "platform/tc002/Interfaces.h"

#include <arpa/inet.h>
#include <net/if.h>
#include <net/if_arp.h>
#include <net/route.h>
#include <sys/ioctl.h>
#include <sys/mount.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>
#include <cstring>

namespace {
bool control(unsigned long request, void* argument) {
    const int connection = socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    const bool ok = connection >= 0 && ioctl(connection, request, argument) == 0;
    const int failure = errno;
    if (connection >= 0) {
        close(connection);
    }
    errno = failure;
    return ok;
}

ifreq requestFor(const std::string& interface) {
    ifreq request = {};
    strncpy(request.ifr_name, interface.c_str(), IFNAMSIZ - 1);
    return request;
}

void put(sockaddr& target, in_addr address) {
    sockaddr_in value = {};
    value.sin_family = AF_INET;
    value.sin_addr = address;
    memcpy(&target, &value, sizeof(value));
}

bool setOne(const std::string& interface, unsigned long request, in_addr address) {
    ifreq change = requestFor(interface);
    put(change.ifr_addr, address);
    return control(request, &change);
}
}  // namespace

bool Interfaces::hasInterface(const std::string& interface) {
    return if_nametoindex(interface.c_str()) != 0;
}

bool Interfaces::setUp(const std::string& interface, bool up) {
    ifreq change = requestFor(interface);
    if (!control(SIOCGIFFLAGS, &change)) {
        return false;
    }
    change.ifr_flags = static_cast<short>(up ? change.ifr_flags | IFF_UP : change.ifr_flags & ~IFF_UP);
    return control(SIOCSIFFLAGS, &change);
}

bool Interfaces::setAddress(const std::string& interface, in_addr address, in_addr netmask) {
    if (!setOne(interface, SIOCSIFADDR, address)) {
        return false;
    }
    if (address.s_addr == 0) {
        return true;
    }
    const in_addr everybody = {address.s_addr | ~netmask.s_addr};
    return setOne(interface, SIOCSIFNETMASK, netmask) && setOne(interface, SIOCSIFBRDADDR, everybody);
}

in_addr Interfaces::address(const std::string& interface) {
    ifreq request = requestFor(interface);
    sockaddr_in found = {};
    if (control(SIOCGIFADDR, &request)) {
        memcpy(&found, &request.ifr_addr, sizeof(found));
    }
    return found.sin_addr;
}

bool Interfaces::setMac(const std::string& interface, const uint8_t (&mac)[6]) {
    ifreq change = requestFor(interface);
    change.ifr_hwaddr.sa_family = ARPHRD_ETHER;
    memcpy(change.ifr_hwaddr.sa_data, mac, sizeof(mac));
    setUp(interface, false);
    const bool ok = control(SIOCSIFHWADDR, &change);
    return setUp(interface, true) && ok;
}

bool Interfaces::setRouter(const std::string& interface, in_addr router) {
    rtentry route = {};
    std::string device = interface;
    put(route.rt_dst, in_addr{});
    put(route.rt_genmask, in_addr{});
    put(route.rt_gateway, router);
    route.rt_dev = &device[0];
    route.rt_flags = RTF_UP | RTF_GATEWAY;
    // The one from before, whatever it was.
    rtentry old = {};
    put(old.rt_dst, in_addr{});
    put(old.rt_genmask, in_addr{});
    old.rt_flags = RTF_UP;
    while (control(SIOCDELRT, &old)) {
    }
    return control(SIOCADDRT, &route);
}

// The system's own list is in a partition that cannot be written, so this one is laid over it.
void Interfaces::setNameServers(const std::vector<in_addr>& servers) {
    constexpr const char* SYSTEM_FILE = "/etc/resolv.conf";
    constexpr const char* OWN_FILE = "/tmp/resolv.conf";
    FILE* file = fopen(OWN_FILE, "we");
    if (file == nullptr) {
        return;
    }
    for (const in_addr& server : servers) {
        fprintf(file, "nameserver %s\n", inet_ntoa(server));
    }
    fputs("options timeout:2 attempts:2\n", file);
    fclose(file);
    struct stat own;
    struct stat shown;
    if (stat(OWN_FILE, &own) == 0 && stat(SYSTEM_FILE, &shown) == 0 &&
        (own.st_dev != shown.st_dev || own.st_ino != shown.st_ino)) {
        mount(OWN_FILE, SYSTEM_FILE, nullptr, MS_BIND, nullptr);
    }
}
