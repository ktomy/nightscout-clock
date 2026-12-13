#include "platform/EmbeddedFiles.h"

#include "EmbeddedFile.h"

DECLARE_EMBEDDED_FILE(indexHtml, data_index_html_gz)
DECLARE_EMBEDDED_FILE(clockEmuJs, data_clockemu_js_gz)
DECLARE_EMBEDDED_FILE(faviconIco, data_favicon_ico_gz)
DECLARE_EMBEDDED_FILE(tzdataJson, data_tzdata_json_gz)
DECLARE_EMBEDDED_FILE(hotspotDetectHtml, data_hotspot_detect_html)

EmbeddedFile EmbeddedFiles::settingsPage() { return embeddedFile(indexHtml_start, indexHtml_end); }
EmbeddedFile EmbeddedFiles::clockPreview() { return embeddedFile(clockEmuJs_start, clockEmuJs_end); }
EmbeddedFile EmbeddedFiles::icon() { return embeddedFile(faviconIco_start, faviconIco_end); }
EmbeddedFile EmbeddedFiles::timezones() { return embeddedFile(tzdataJson_start, tzdataJson_end); }
EmbeddedFile EmbeddedFiles::captivePortalPage() {
    return embeddedFile(hotspotDetectHtml_start, hotspotDetectHtml_end);
}
