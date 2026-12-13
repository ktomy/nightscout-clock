#ifdef WOKWI

#include "serial/WokwiConsole.h"

#include <cstdio>
#include <string>

#include "managers/BGSourceManager.h"
#include "managers/DisplayManager.h"
#include "managers/ServerManager.h"
#include "platform/Console.h"
#include "utilities/Text.h"

namespace {

std::string inputLine;

void answer(const std::string& line) {
    const std::string text = line + "\n";
    Console::write(text.data(), text.size());
}

BGSourceApi* apiSource() {
    if (bgSourceManager.getCurrentSourceType() != BG_SOURCE::API) {
        return nullptr;
    }
    return static_cast<BGSourceApi*>(bgSourceManager.getSource());
}

void addReading(const std::string& arguments) {
    int sgv = 0;
    int trend = static_cast<int>(BG_TREND::FLAT);
    int minutesAgo = 0;
    if (sscanf(arguments.c_str(), "%d %d %d", &sgv, &trend, &minutesAgo) < 1 || sgv <= 0 || trend < 0 ||
        trend > static_cast<int>(BG_TREND::RATE_OUT_OF_RANGE) || minutesAgo < 0) {
        answer("WOKWI_ERROR usage: bg <sgv> [trend] [minutes_ago]");
        return;
    }
    auto source = apiSource();
    if (source == nullptr) {
        answer("WOKWI_ERROR the data source is not API");
        return;
    }
    auto now = ServerManager.getUtcEpoch();
    if (now < 1700000000) {
        answer("WOKWI_ERROR the time is not synchronized yet");
        return;
    }

    GlucoseReading reading;
    reading.sgv = sgv;
    reading.trend = static_cast<BG_TREND>(trend);
    reading.epoch = now - minutesAgo * 60;
    source->addReadings({reading});
    answer(
        "WOKWI_OK bg " + std::to_string(sgv) + " trend " + std::to_string(trend) + " epoch " +
        std::to_string(reading.epoch));
}

void clearReadings() {
    auto source = apiSource();
    if (source == nullptr) {
        answer("WOKWI_ERROR the data source is not API");
        return;
    }
    source->clearReadings();
    answer("WOKWI_OK clear");
}

void printScreen() {
    std::string line = "WOKWI_SCREEN ";
    char hex[7];
    for (const Rgb& pixel : DisplayManager.getFrame()) {
        snprintf(hex, sizeof(hex), "%02x%02x%02x", pixel.r, pixel.g, pixel.b);
        line += hex;
    }
    answer(line);
    answer("WOKWI_OK screen");
}

void runCommand(const std::string& input) {
    const std::string line = Text::trim(input);
    if (line.empty()) {
        return;
    }
    const size_t space = line.find(' ');
    const std::string command = line.substr(0, space);
    const std::string arguments = space == std::string::npos ? "" : line.substr(space + 1);

    if (command == "bg") {
        addReading(arguments);
    } else if (command == "clear") {
        clearReadings();
    } else if (command == "screen") {
        printScreen();
    } else {
        answer("WOKWI_ERROR unknown command: " + command);
    }
}

}  // namespace

void wokwiConsoleTick() {
    for (int next = Console::read(); next >= 0; next = Console::read()) {
        const char c = static_cast<char>(next);
        if (c == '\n' || c == '\r') {
            runCommand(inputLine);
            inputLine = "";
        } else if (inputLine.length() < 64) {
            inputLine += c;
        }
    }
}

#endif  // WOKWI
