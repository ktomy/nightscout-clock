#ifndef DisplayManager_h
#define DisplayManager_h

#include <Arduino.h>

#include <atomic>

#include "BrightnessValue.h"
#include "enums.h"

// Global Matrix variables
#define MATRIX_WIDTH 32
#define MATRIX_HEIGHT 8

class DisplayManager_ {
private:
    uint8_t currentBrightness = 128;
    std::atomic<int> pendingBrightnessSteps{0};
    std::atomic<int> pendingBrightnessValue{-1};

public:
    static DisplayManager_& getInstance();
    void setup();
    void applySettings();
    void tick();

    void HSVtext(int16_t x, int16_t y, const char* text, bool clear, byte textCase);
    // Converts a FastLED hue, saturation and value to an RGB565 color.
    uint16_t hsvToRgb(uint8_t h, uint8_t s, uint8_t v);
    // A full-saturation rainbow color for `hue`. Below an eighth of the brightness range, a channel
    // below full strength goes dark, so the hue steps through six colors of fully lit channels instead.
    uint16_t rainbowColor(uint8_t hue);
    void printText(
        int16_t x, int16_t y, const char* text, TEXT_ALIGNMENT alignment, byte textCase,
        bool updateMatrix = false);
    void setTextColor(uint16_t color);
    void clearMatrix(bool updateMatrix = false);
    void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color);
    // Like drawBitmap, but each pixel carries its own palette index instead of a single mask color.
    // sprite[] holds one index per pixel (0 = transparent, skip); palette[] holds the color for
    // index N at palette[N-1]. Arrays may be in RAM or memory-mapped PROGMEM on ESP32.
    void drawIndexedSprite(
        int16_t x, int16_t y, const uint8_t sprite[], int16_t w, int16_t h, const uint16_t palette[]);
    // Scrolls the message in white, readable at any brightness, until the clock restarts itself
    // after 160 s; with `restart` false, scrolls it once and returns.
    void showFatalError(String errorMessage, bool restart = true);
    void scrollColorfulText(String message);
    void drawPixel(uint8_t x, uint8_t y, uint16_t color, bool updateMatrix = false);
    void leftButton();
    void rightButton();
    void leftButtonLong();
    void rightButtonLong();
    void selectButton();
    void selectButtonLong();
    void requestBrightnessStep();
    void requestPreviousBrightnessStep();
    void requestBrightnessValue(const BrightnessValue& value);
    BrightnessValue getBrightnessValue() const;
    void setPower(bool power);
    void setBrightness(int bri);
    uint8_t getBrightness() const { return currentBrightness; }
    void update();
    bool isBrightnessOverlayActive() const;
    void clearMatrixPart(uint8_t x, uint8_t y, uint8_t width, uint8_t height, bool updateMatrix = false);
    float getTextWidth(const char* text, byte textCase);
    void setFont(FONT_TYPE fontType);

private:
    void startBrightnessOverlay();
    void showBrightnessOverlay();
    String brightnessOverlayText() const;
    void applyBrightnessValue(const BrightnessValue& value);
    void selectButtonPrevious();
    void pushFrame();

    FONT_TYPE currentFontType = FONT_TYPE::MEDIUM;
    bool brightnessOverlayActive = false;
    // "OFF" was selected: the overlay shows it, and the display goes dark when the overlay ends.
    bool powerOffAfterBrightnessOverlay = false;
    unsigned long brightnessOverlayStarted = 0;
    unsigned long brightnessOverlayLastDraw = 0;
};

extern DisplayManager_& DisplayManager;

#endif
