# Arduino-free core

## Why

- Most of the firmware can only be tested on a clock, because nearly every file uses Arduino or ESP32
  headers. The host tests cover a few small headers.
- NSClock should be easy to move to hardware that is neither ESP32 nor Arduino. The example is the Ulanzi
  TC002: embedded Linux on ARM, a 52x16 panel behind SPI, three buttons and a knob as Linux input events, a
  battery read over UART, a speaker instead of a buzzer, and no light or temperature sensor. The port tried
  for it had to rewrite the clock, because nothing could be reused.

## Goals

- Everything in `src/` outside `src/platform/tc001/` is C++17 that compiles with a desktop compiler. It may
  use the standard library, POSIX time functions, ArduinoJson (which needs no Arduino), and the interfaces
  in `src/platform/`.
- The host tests run the real managers, faces, data sources and web API.
- The firmware behaves as before, except for existing bugs found on the way. Each is fixed in a commit of
  its own with a test, so that the refactoring commits change no behavior.

## Not included

- A TC002 port, faces for 52x16, or changes to settings, the HTTP API or the settings page.

## Approaches considered

1. **Interfaces with one implementation per platform (chosen).** Serves both goals. Touches most files.
2. **An imitation of Arduino for the host**, as the web preview had. Quick, and good enough for tests, but a
   port would have to carry the imitation, and the code would keep depending on Arduino's behavior.
3. **Moving more logic into small Arduino-free headers**, as before. Low risk, but what connects the pieces,
   where most bugs are, stays untestable.

## Structure

```
src/                   the clock: App, and a directory each for managers, faces, data sources, settings,
                       readings, fonts, the serial port and utilities
src/platform/*.h       what the clock needs from the hardware and the system
src/platform/tc001/    the only code that may use Arduino or ESP-IDF
web/emulator/          the same interfaces for the web preview
test/host/             the same interfaces for tests, with time, network and input under the test's control
```

A platform is chosen by linking one implementation, as `ConfigStore` already was for the web preview. Plain
functions do for what exists once (time, panel, buttons); objects with several instances or a lifetime are
abstract classes (HTTP client, web server, web request).

| Interface | What it covers |
|---|---|
| `System` | milliseconds, UTC time, NTP, waiting, restart, random bytes |
| `Memory` | free memory for the logs, and a restart when it runs out |
| `Console` | where log lines go, and where Improv's commands come from |
| `LedPanel` | showing a finished RGB frame at a brightness |
| `Buttons` | whether a button is down; clicks and long presses are recognized in portable code |
| `Sensors` | battery, light, temperature and humidity; each can be missing |
| `Speaker` | playing a parsed melody |
| `Wifi` | joining, scanning, the setup network; when to do so is decided in portable code, unless the system manages WiFi itself |
| `HttpClient` | requests to data sources, with the answer as text or as it arrives |
| `WebServer` | routes, JSON bodies, uploads |
| `ConfigStore` | the saved settings, secrets, and factory settings |
| `FirmwareSlots` | writing, checking and choosing firmware |
| `EmbeddedFiles` | the settings page's files |

## Decisions

- **`std::string` replaces `String`.** They differ when memory runs out: `String` silently stays short,
  `std::string` throws. An uncaught throw would restart the clock, so HTTP bodies are cut short as before,
  and a data source's poll and a web request each end with an error instead.
- **Our own frame buffer and text drawing** replace Adafruit GFX and NeoMatrix, with the same gamma and
  rounding. FastLED stays in the TC001 part, to drive the LEDs.
- **The HTTP interfaces keep the shape of the libraries used until now**, with options that stay set between
  requests. The smallest change to the data sources is the safest.
- **`main.cpp` becomes `App`**, portable, and a small ESP32 entry point.
- **The ESP32 restart never returns**, and code relies on it. On the host it throws, which ends the code
  under test the same way.

## What a port needs

- An implementation of `src/platform/*.h`, and a build that leaves `src/platform/tc001/` out.
- For another display size, `MATRIX_WIDTH` and `MATRIX_HEIGHT` set by the build, and faces drawn for it with
  their own implementation of `src/faces/FaceSet.h`. Messages are placed in the middle of any size.
- Where the system joins the networks, as on the TC002, `Wifi::isManagedBySystem()` returns true. The clock
  then opens no setup network and never changes the connection.

Left until there is a port to try them on, because the right shape depends on the hardware:

- **Input:** `Buttons` answers only whether one of three buttons is down. A knob, and presses shorter than a
  request, need a queue of events.
- **Missing hardware:** nothing tells the settings page that there is no light sensor, or that the system
  manages WiFi, so it offers settings without effect. Automatic brightness is the factory default.
- **Updates:** `FirmwareSlots` expects two copies of the firmware. The TC002 has room for one in its
  application partition.
- **The settings page's preview** is fixed to 32x8.
- **PlatformIO** compiles everything in `src/`, so another platform there has to be left out of its build.

## Verification

- Before the change, every face was recorded with the display code of 1.5.1: 5,214 checks over value ranges,
  ages, units, options, buttons, brightness, schedule, cycling and surprise mode. The host tests got the same
  pixels, and keep comparing with them (`test/golden/display.txt`).
- Button recognition was compared with Button2, and URL handling with LCBUrl, on generated input.
  - Buttons: the same clicks and long presses while the main loop runs evenly, except for presses within one
    pass of the loop of a limit (50, 500 or 1,000 ms). When a request holds up the loop, Button2 lost a press
    released meanwhile, or took a short one for a long one. Now it is a click, or a long press if the button
    was seen down for long enough.
  - Addresses: the same, except where a `?` follows the host directly, which LCBUrl took apart wrongly.
- The host tests run with the address and undefined-behavior sanitizers.
- The firmware and the web preview are built after every step. The firmware has to keep fitting its update
  slot (2,031,616 bytes) with room to spare, because updates over WiFi depend on it.
- TLS connections, memory use, the web server and firmware updates are tested on a clock, with firmware
  installed over WiFi.
