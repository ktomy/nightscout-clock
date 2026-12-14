#include "platform/EmbeddedFiles.h"

#include "platform/tc002/EmbeddedFile.h"

// The page and its preview are built for this clock's display (web/clocks.mjs).
EMBED_FILE(settingsPage, "tc002/index.html.gz")
EMBED_FILE(clockPreview, "tc002/clockemu.js.gz")
EMBED_FILE(icon, "favicon.ico.gz")
EMBED_FILE(timezones, "tzdata.json.gz")
EMBED_FILE(captivePortalPage, "hotspot-detect.html")

EmbeddedFile EmbeddedFiles::settingsPage() { return embeddedFile(settingsPage_start, settingsPage_end); }
EmbeddedFile EmbeddedFiles::clockPreview() { return embeddedFile(clockPreview_start, clockPreview_end); }
EmbeddedFile EmbeddedFiles::icon() { return embeddedFile(icon_start, icon_end); }
EmbeddedFile EmbeddedFiles::timezones() { return embeddedFile(timezones_start, timezones_end); }
EmbeddedFile EmbeddedFiles::captivePortalPage() {
    return embeddedFile(captivePortalPage_start, captivePortalPage_end);
}
