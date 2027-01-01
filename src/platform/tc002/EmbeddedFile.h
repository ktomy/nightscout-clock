#ifndef TC002_EMBEDDED_FILE_H
#define TC002_EMBEDDED_FILE_H

#include "platform/EmbeddedFiles.h"

// Puts a file from data/ into the program; scripts/tc002/build.sh passes the directory to the assembler.
#define EMBED_FILE(name, path)                                                                    \
    __asm__(".section .rodata\n.global " #name "_start\n.global " #name "_end\n.balign 4\n" #name \
            "_start:\n.incbin \"" path "\"\n" #name "_end:\n.byte 0\n.previous\n");               \
    extern "C" const uint8_t name##_start[];                                                      \
    extern "C" const uint8_t name##_end[];

inline EmbeddedFile embeddedFile(const uint8_t* start, const uint8_t* end) {
    return {start, static_cast<size_t>(end - start)};
}

#endif
