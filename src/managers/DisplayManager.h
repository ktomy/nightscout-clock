#ifndef DisplayManager_h
#define DisplayManager_h

#include <atomic>
#include <functional>
#include <string>

#include "enums.h"
#include "managers/BrightnessValue.h"
#include "utilities/Canvas.h"

class DisplayManager_ {
private:
    Canvas canvas;
    // What the LEDs get: currentBrightness, or 0 while the display is off.
    uint8_t ledBrightness = 0;
    uint8_t currentBrightness = 128;
    std::atomic<int> pendingBrightnessSteps{0};
    std::atomic<int> pendingBrightnessValue{-1};

public:
    // The y for a line of small text in the middle of the display's height; a text's y is the row below
    // its capitals.
    static int16_t messageY();

    static DisplayManager_& getInstance();
    void setup();
    void applySettings();
    void tick();

    void HSVtext(int16_t x, int16_t y, const char* text, bool clear, uint8_t textCase);
    void printText(
        int16_t x, int16_t y, const char* text, TEXT_ALIGNMENT alignment, uint8_t textCase,
        bool updateMatrix = false);
    void setTextColor(uint16_t color);
    // See Canvas::setTextColors().
    void setTextColors(std::function<uint16_t(int x)> colorAt);
    void clearMatrix(bool updateMatrix = false);
    void drawBitmap(int16_t x, int16_t y, const uint8_t bitmap[], int16_t w, int16_t h, uint16_t color);
    // Like drawBitmap, but each pixel carries its own palette index instead of a single mask color.
    // sprite[] holds one index per pixel (0 = transparent, skip); palette[] holds the color for
    // index N at palette[N-1].
    void drawIndexedSprite(
        int16_t x, int16_t y, const uint8_t sprite[], int16_t w, int16_t h, const uint16_t palette[]);
    // A word or two in the middle of the display, in place of what was there. showMessage() also sends
    // them to the LEDs.
    void drawMessage(const std::string& text, uint16_t color);
    void showMessage(const std::string& text, uint16_t color);
    // Scrolls the message in white, readable at any brightness, until the clock restarts itself
    // after 160 s; with `restart` false, scrolls it once and returns.
    void showFatalError(std::string errorMessage, bool restart = true);
    void scrollColorfulText(std::string message);
    void drawPixel(uint8_t x, uint8_t y, uint16_t color, bool updateMatrix = false);
    // See Canvas::blendPixel().
    void blendPixel(int x, int y, uint16_t color, int coverage);
    void leftButton();
    void rightButton();
    void leftButtonLong();
    void rightButtonLong();
    void selectButton();
    void selectButtonLong();
    // Turns the display brighter by this many steps, or darker when negative. Unlike the buttons, the
    // knob sets the brightness for good: it is saved once the knob rests.
    void turnKnob(int steps);
    void requestBrightnessStep();
    void requestPreviousBrightnessStep();
    void requestBrightnessValue(const BrightnessValue& value);
    BrightnessValue getBrightnessValue() const;
    void setPower(bool power);
    void setBrightness(int bri);
    uint8_t getBrightness() const { return currentBrightness; }
    // The frame as drawn last, whether or not the LEDs show it yet, and the brightness they show.
    const Canvas::Frame& getFrame() const { return canvas.pixels(); }
    uint8_t getLedBrightness() const { return ledBrightness; }
    void update();
    bool isBrightnessOverlayActive() const;
    void clearMatrixPart(uint8_t x, uint8_t y, uint8_t width, uint8_t height, bool updateMatrix = false);
    float getTextWidth(const char* text, uint8_t textCase);
    void setFont(FONT_TYPE fontType);
    // For a face that has a font of its own.
    void setFont(const ClockFont& font);

private:
    void startBrightnessOverlay();
    void showBrightnessOverlay();
    std::string brightnessOverlayText() const;
    void applyBrightnessValue(const BrightnessValue& value);
    void selectButtonPrevious();
    void startPowerOff();
    void saveKnobBrightness();
    void pushFrame();

    FONT_TYPE currentFontType = FONT_TYPE::SMALL;
    bool brightnessOverlayActive = false;
    // "OFF" was selected: the overlay shows it, and the display goes dark when the overlay ends.
    bool powerOffAfterBrightnessOverlay = false;
    uint32_t brightnessOverlayStarted = 0;
    uint32_t brightnessOverlayLastDraw = 0;
    bool knobBrightnessUnsaved = false;
    uint32_t knobTurnedAt = 0;
};

extern DisplayManager_& DisplayManager;

#endif
