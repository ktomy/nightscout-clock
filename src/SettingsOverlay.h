#ifndef SETTINGSOVERLAY_H
#define SETTINGSOVERLAY_H

#include <ArduinoJson.h>

// Lays `over` onto `base`. Objects merge key by key at every depth; anything else in `over`, a value
// or an array, replaces what `base` has. Stored settings laid over the factory settings this way keep
// every saved value, and a setting added in a later firmware takes its factory value, however deeply
// it is nested.
inline void overlaySettings(JsonVariant base, JsonVariantConst over) {
    if (!over.is<JsonObjectConst>() || !base.is<JsonObject>()) {
        base.set(over);
        return;
    }
    JsonObject target = base.as<JsonObject>();
    for (JsonPairConst pair : over.as<JsonObjectConst>()) {
        JsonVariant existing = target[pair.key()];
        if (pair.value().is<JsonObjectConst>() && existing.is<JsonObject>()) {
            overlaySettings(existing, pair.value());
        } else {
            target[pair.key()] = pair.value();
        }
    }
}

// Call after overlaySettings. The settings hold the faces that are off, so a face a firmware adds comes
// up switched on for a clock set up before it. The sensor, pump, and IoB and CoB faces are to start off
// there too: while the saved settings lack the factory settings' "device_faces_added", they are added to
// the saved list. The next save stores the marker, and from then on the list decides.
inline void keepNewFacesOff(JsonVariant settings, JsonVariantConst saved) {
    if (!(settings["device_faces_added"] | false) || !saved["device_faces_added"].isNull() ||
        !saved["inactive_faces"].is<JsonArrayConst>()) {
        return;
    }
    JsonArray inactive = settings["inactive_faces"];
    for (const char* face : {"sensor", "pump", "iob_cob"}) {
        bool listed = false;
        for (JsonVariantConst id : inactive) {
            listed = listed || id == face;
        }
        if (!listed) {
            inactive.add(face);
        }
    }
}

#endif
