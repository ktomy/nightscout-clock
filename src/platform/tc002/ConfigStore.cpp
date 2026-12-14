#include "platform/ConfigStore.h"

#include <dirent.h>
#include <unistd.h>

#include <cerrno>
#include <cstring>

#include "globals.h"
#include "platform/tc002/EmbeddedFile.h"
#include "platform/tc002/Files.h"
#include "platform/tc002/SystemNetwork.h"
#include "settings/SettingsOverlay.h"

EMBED_FILE(configInitial, "config_initial.json")
EMBED_FILE(configTc002, "config_tc002.json")

namespace {
const std::string SETTINGS_FILE = DATA_DIRECTORY "/settings.json";
const std::string SECRETS_DIRECTORY = DATA_DIRECTORY "/secrets";

void deserializeEmbedded(JsonDocument& doc, EmbeddedFile file) {
    const DeserializationError error =
        deserializeJson(doc, reinterpret_cast<const char*>(file.data), file.size);
    if (error) {
        DEBUG_PRINTF("Built-in settings could not be read: %s", error.c_str());
    }
}
}  // namespace

void ConfigStore::setup() { Files::makeDirectory(SECRETS_DIRECTORY); }

ConfigStore::ReadResult ConfigStore::read(std::string& json) {
    if (Files::read(SETTINGS_FILE, json)) {
        return json.empty() ? ReadResult::NOTHING_SAVED : ReadResult::OK;
    }
    if (errno == ENOENT) {
        return ReadResult::NOTHING_SAVED;
    }
    DEBUG_PRINTF("The settings could not be read: %s", strerror(errno));
    return ReadResult::FAILED;
}

bool ConfigStore::write(const std::string& json) { return Files::write(SETTINGS_FILE, json); }

std::string ConfigStore::readSecret(const char* key) {
    std::string value;
    Files::read(SECRETS_DIRECTORY + "/" + key, value);
    return value;
}

bool ConfigStore::writeSecret(const char* key, const std::string& value) {
    const std::string path = SECRETS_DIRECTORY + "/" + key;
    if (value.empty()) {
        return unlink(path.c_str()) == 0 || errno == ENOENT;
    }
    return Files::write(path, value);
}

void ConfigStore::eraseSecrets() {
    DIR* directory = opendir(SECRETS_DIRECTORY.c_str());
    if (directory == nullptr) {
        return;
    }
    while (const dirent* entry = readdir(directory)) {
        unlink((SECRETS_DIRECTORY + "/" + entry->d_name).c_str());
    }
    closedir(directory);
}

void ConfigStore::loadFactorySettings(JsonDocument& doc) {
    deserializeEmbedded(doc, embeddedFile(configInitial_start, configInitial_end));
    JsonDocument own;
    deserializeEmbedded(own, embeddedFile(configTc002_start, configTc002_end));
    overlaySettings(doc.as<JsonVariant>(), own.as<JsonVariantConst>());

    // When the clock first starts after the installation, it stays in the network that Ulanzi's firmware
    // was in. A factory reset, which has settings to replace, forgets it.
    std::string ssid;
    std::string password;
    if (!Files::exists(SETTINGS_FILE) && SystemNetwork::read(ssid, password)) {
        doc["ssid"] = ssid;
        doc["password"] = password;
    }
}
