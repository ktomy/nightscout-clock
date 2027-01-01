#include "platform/FirmwareSlots.h"

#include <Arduino.h>
#include <Update.h>
#include <esp_image_format.h>
#include <esp_ota_ops.h>
#include <esp_partition.h>
#include <esp_system.h>
#include <esp_timer.h>

// The core marks a new firmware as working before setup() runs, so one that crashes in setup() would
// restart forever. Returning true leaves that to confirmRunning(): until then, a restart makes the
// bootloader return to the previous firmware.
extern "C" bool verifyRollbackLater() { return true; }

FirmwareSlots::OtherFirmware FirmwareSlots::checkOther() {
    const esp_partition_t* other = esp_ota_get_next_update_partition(NULL);
    if (other == nullptr) {
        return OtherFirmware::NONE;
    }
    esp_partition_pos_t position = {other->address, other->size};
    esp_image_metadata_t image;
    if (esp_image_verify(ESP_IMAGE_VERIFY_SILENT, &position, &image) != ESP_OK) {
        return OtherFirmware::NONE;
    }
    esp_ota_img_states_t state;
    bool failed = esp_ota_get_state_partition(other, &state) == ESP_OK &&
                  (state == ESP_OTA_IMG_INVALID || state == ESP_OTA_IMG_ABORTED);
    return failed ? OtherFirmware::FAILED : OtherFirmware::WORKING;
}

size_t FirmwareSlots::readOther(size_t offset, uint8_t* buffer, size_t size) {
    const esp_partition_t* other = esp_ota_get_next_update_partition(NULL);
    if (other == nullptr || offset >= other->size) {
        return 0;
    }
    if (size > other->size - offset) {
        size = other->size - offset;
    }
    if (esp_partition_read(other, offset, buffer, size) != ESP_OK) {
        return 0;
    }
    return size;
}

// Update writes a firmware's first bytes last, and changes the slot to start only when it is complete
// and checked.
bool FirmwareSlots::beginUpdate(size_t size) { return Update.begin(size, U_FLASH); }

bool FirmwareSlots::writeUpdate(const uint8_t* data, size_t size) {
    return Update.write(const_cast<uint8_t*>(data), size) == size;
}

size_t FirmwareSlots::missingBytes() { return Update.remaining(); }

bool FirmwareSlots::endUpdate() { return Update.end(); }

void FirmwareSlots::abandonUpdate() { Update.abort(); }

const char* FirmwareSlots::error() { return Update.errorString(); }

// rollBack() checks the whole firmware before switching to it.
bool FirmwareSlots::selectOther() { return Update.rollBack(); }

bool FirmwareSlots::confirmRunning() {
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) != ESP_OK ||
        state != ESP_OTA_IMG_PENDING_VERIFY) {
        return true;
    }
    return esp_ota_mark_app_valid_cancel_rollback() == ESP_OK;
}

void FirmwareSlots::beforeRestart(void callback()) { esp_register_shutdown_handler(callback); }

static void restartNow(void*) { ESP.restart(); }

void FirmwareSlots::restartAfter(uint32_t ms) {
    esp_timer_create_args_t arguments = {};
    arguments.callback = restartNow;
    arguments.name = "restart";
    esp_timer_handle_t timer;
    if (esp_timer_create(&arguments, &timer) != ESP_OK ||
        esp_timer_start_once(timer, ms * 1000ULL) != ESP_OK) {
        ESP.restart();
    }
}
