#ifndef PLATFORM_EMBEDDEDFILES_H
#define PLATFORM_EMBEDDEDFILES_H

#include <cstddef>
#include <cstdint>

struct EmbeddedFile {
    const uint8_t* data;
    size_t size;
};

// The settings page's files, built into the firmware. All but the captive portal page are gzipped.
namespace EmbeddedFiles {
EmbeddedFile settingsPage();
EmbeddedFile clockPreview();
EmbeddedFile icon();
EmbeddedFile timezones();
EmbeddedFile captivePortalPage();
}  // namespace EmbeddedFiles

#endif
