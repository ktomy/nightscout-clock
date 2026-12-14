#include "platform/tc002/Files.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#include <cstdio>

bool Files::exists(const std::string& path) { return access(path.c_str(), F_OK) == 0; }

bool Files::makeDirectory(const std::string& path) {
    const size_t slash = path.rfind('/');
    if (mkdir(path.c_str(), 0700) == 0 || errno == EEXIST) {
        return true;
    }
    return errno == ENOENT && slash != std::string::npos && slash > 0 &&
           makeDirectory(path.substr(0, slash)) && mkdir(path.c_str(), 0700) == 0;
}

bool Files::read(const std::string& path, std::string& contents) {
    const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (file < 0) {
        return false;
    }
    std::string all;
    char piece[4096];
    ssize_t got;
    while ((got = ::read(file, piece, sizeof(piece))) > 0) {
        all.append(piece, static_cast<size_t>(got));
    }
    const int failure = errno;
    close(file);
    errno = failure;
    if (got < 0) {
        return false;
    }
    contents = std::move(all);
    return true;
}

void Files::syncDirectory(const std::string& path) {
    const int directory = open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC);
    if (directory >= 0) {
        fsync(directory);
        close(directory);
    }
}

bool Files::write(const std::string& path, const std::string& contents) {
    const std::string directory = path.substr(0, path.rfind('/'));
    const std::string temporary = path + ".new";
    if (!makeDirectory(directory)) {
        return false;
    }
    const int file = open(temporary.c_str(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (file < 0) {
        return false;
    }
    size_t done = 0;
    while (done < contents.size()) {
        const ssize_t written = ::write(file, contents.data() + done, contents.size() - done);
        if (written <= 0) {
            break;
        }
        done += static_cast<size_t>(written);
    }
    bool ok = done == contents.size() && fsync(file) == 0;
    ok = close(file) == 0 && ok;
    if (!ok || rename(temporary.c_str(), path.c_str()) != 0) {
        unlink(temporary.c_str());
        return false;
    }
    syncDirectory(directory);
    return true;
}

bool Files::tell(const std::string& path, const std::string& text) {
    const int file = open(path.c_str(), O_WRONLY | O_CLOEXEC);
    if (file < 0) {
        return false;
    }
    const bool ok = ::write(file, text.data(), text.size()) == static_cast<ssize_t>(text.size());
    close(file);
    return ok;
}
