# Repository Guidelines

## Project Structure & Module Organization

`src/` contains the main firmware code and is the primary place contributors will work. Its root has `App`, which handles startup and the main loop and wires the subsystems together, and the shared definitions in `globals.*` and `enums.h`. Everything else is in a directory by what it is:

- `managers/`: the parts of the clock that exist once, each with the rules that belong to it, such as `BGAlarmSchedule.h`, `ButtonPress.h` and `Photocell.h`.
  - `BGDisplayManager`, `DisplayManager`: display update flow, screen state, and rendering coordination.
  - `BGSourceManager`: creates and runs the configured data source.
  - `SettingsManager`: loading and saving the settings.
  - `BGAlarmManager`: threshold checking, snoozing, and alarm behavior.
  - `PeripheryManager`: hardware-facing device input and peripheral handling.
  - `WifiManager`: joining and keeping the WiFi network, and the setup network.
  - `ServerManager`: the embedded web/configuration server exposed by the device, and the time.
  - `FirmwareUpdateManager`: installing firmware and going back to the previous one.
- `faces/`: clock face implementations and rendering logic for the different display layouts (`BGDisplayFace*`). Each display size has its own, with the same IDs and settings, in `32x8/` (Ulanzi TC001) and `52x16/` (Ulanzi TC002), where `FaceSet.cpp` lists them, `DisplayStyle.cpp` has the fonts, and a build takes one of the two. `FaceSet.h` is how the rest of the code gets them.
- `sources/`: glucose data providers such as Nightscout, Dexcom, LibreLinkUp, Medtrum, Medtronic, and API-backed input (`BGSource*`), and the parsers for their answers.
- `settings/`: the settings model, its parts, migration and overlay (`Settings*`).
- `readings/`: glucose readings and device values, with their units, color bands and text.
- `serial/`: what listens on the serial port: the integration layer that consumes the Improv protocol code (`improv.*`) during initial Wi-Fi setup, and the commands of the Wokwi build.
- `fonts/`: the fonts of the display and their format.
- `utilities/`: general helpers that know nothing about glucose: `Canvas`, `Rtttl`, `Url`, `Text`, `Sha`, `Log` and other small files.
- `platform/*.h`: what the clock needs from the hardware and the system: time, panel, buttons, sensors, speaker, WiFi, HTTP client, web server, storage and firmware slots.
- `platform/tc001/`: these for the Ulanzi TC001, an ESP32 clock, with the entry point `main.cpp`. The only place for Arduino and ESP-IDF code.
- `platform/tc002/`: these for the Ulanzi TC002, an ARM Linux clock, with the entry point `main.cpp` and `Launcher.cpp`, which the clock's system loads and which chooses the firmware to start. `docs/tc002.md` has the build commands, `docs/superpowers/specs/2026-12-13-tc002-port-design.md` the reasons.

Everything in `src/` outside `platform/tc001/` and `platform/tc002/` is plain C++17 without Arduino, so that the host tests can run it and the clock can move to other hardware. It uses the standard library, ArduinoJson and `platform/*.h`: `std::string` instead of `String`, `System::millis()` instead of `millis()`. When it needs something new from the hardware, add it to the fitting header in `platform/` as a question or an action ("is the button down", not "read pin 26"), and implement it in all four places: `platform/tc001/`, `platform/tc002/`, `test/host/` (the tests), and `web/emulator/` (the clock preview) if the display code uses it. Decisions, such as when to retry or what a long press is, stay in the portable code, where tests reach them. A port to other hardware is one more implementation; the design document below lists what else it needs. `docs/superpowers/specs/2026-12-13-arduino-free-core-design.md` has the reasons.

When adding firmware behavior, prefer extending the existing module family instead of creating unrelated one-off files. Includes give the path from `src/`, also within a directory: `#include "managers/DisplayManager.h"`.

There is no `lib/`: libraries come from PlatformIO (`lib_deps` in `platformio.ini`), and only `platform/tc001/` may use those that need Arduino. Third-party code that is copied into the repository goes into the fitting directory of `src/`, with its origin and license at the top, as in `fonts/AwtrixFont.h` and `serial/improv.h`.

`data/` contains the web assets and factory settings (`data/config_initial.json`) that the firmware build embeds (`board_build.embed_files` in `platformio.ini`, read through `src/platform/EmbeddedFiles.h`); there is no filesystem image. The configuration UI source is in `web/src/`, with the original icon and timezone JSON in `web/src/assets/`. Before every firmware build, `scripts/build_web.py` runs `node web/emulator/build.mjs`, which compiles the display code from `src/` (faces, display, settings, periphery and alarm managers, fonts) to WebAssembly as `data/clockemu.js.gz`, the UI's clock preview, and then `node web/build.mjs` to generate `data/index.html.gz`, `data/favicon.ico.gz`, and `data/tzdata.json.gz`. These outputs are ignored by Git; commit their sources instead. Node.js must match the version in `.node-version`; no npm packages are required. `web/clocks.mjs` has what the page needs to know about each clock: these commands build for the TC001, and with `--clock tc002` into `data/tc002/`. `data/config_tc002.json` is laid over `data/config_initial.json` for the factory settings of the TC002. The preview also needs Emscripten (the version printed by `node web/emulator/build.mjs --emsdk-version`) and the ArduinoJson that PlatformIO installs, so a firmware build stops without them; the preview is recompiled only when its inputs change.

Settings are stored as one JSON entry in the `config` NVS partition (`src/platform/tc001/ConfigStore.cpp`), not a file. The flash has two firmware slots (`partitions.csv`): `src/managers/FirmwareUpdateManager.*` installs firmware uploaded from the settings page or `scripts/ota.sh` into the slot not running, keeps the previous one for going back, and returns to it when a newly installed firmware crashes before it has run for a minute.

`test/` contains the host-side tests; see Testing Guidelines.

`server/carelink-login/` is the CareLink sign-in helper, a Node.js service (no npm packages) that streams a server-side Chrome to the user so they can complete CareLink's reCAPTCHA sign-in for their clock; it is not part of the firmware. See its README.

`www/` is the project site at https://nsclock.app/, served by GitHub Pages: the home page with the browser installer, and the debug installer under `www/debug/`; it is not part of the firmware. The release workflow (`.github/workflows/build_release.yml`) publishes each release tag as a GitHub release with the firmware for the TC001 and the TC002, release and debug, the installer for the TC002, and the face simulator, which is the same clock preview, `data/clockemu.js.gz`, as a standalone page built from `web/simulator/` by `node web/build.mjs --simulator`, plus the factory settings that the home page's live clock starts from. `.github/workflows/deploy_site.yml` deploys `www/` with those assets unpacked into `www/artifacts/`, `www/debug/artifacts/` and `www/simulator/`: after every release, and whenever `www/` changes on `main`, using the release named by `data/version.txt`. `scripts/` contains contributor tooling for local build, upload, monitoring, formatting and whitespace checks, release, and emulator/test-data tasks. Core firmware build configuration lives in `platformio.ini` and `partitions.csv`; `wokwi.toml` and `diagram.json` describe the Wokwi simulator project (see "Testing in the Wokwi simulator").

## Build, Test, and Development Commands

Use the IDE's PlatformIO actions or the helper scripts in `scripts/`; avoid calling `platformio` directly from the shell for normal development.

### Build and flash workflows

- `scripts/build.sh`: the usual local build command for firmware changes.
- `scripts/build.sh --upload --monitor`: the usual edit-build-flash-monitor loop when testing on hardware.
- `scripts/ota.sh [--release] [--no-build] [--url <address>] [--password <password>]`: builds and installs the firmware over WiFi, the way the settings page installs an update, without a USB cable.

### Less common helpers

- `scripts/monitor.sh`: opens the serial monitor directly and saves logs under `logs/` using PlatformIO's `log2file` filter.
- `scripts/reset.sh`: use this if the device becomes unstable and does not restart cleanly after upload.
- `scripts/upload.sh --all`: also writes the bootloader and partition table; needed once on a clock with the layout from before firmware updates (1.3.5 and earlier).
- `scripts/ns_emulator.py`: sends sample glucose entries to the device API for testing data processing and display behavior. Requires the clock's data source set to "API"; see the script's docstring for usage.
- `scripts/clock_address.py`: resolves the clock's address for scripts that call its API: `--url` first, then the git-ignored `.local_clock_ip` file in the repository root. New scripts that call the clock should use it.
- `scripts/tc002/build.sh [--release] [--install [address]]`: builds the firmware for the Ulanzi TC002, without PlatformIO, and installs it over WiFi on a clock with any firmware. `scripts/ota.sh --tc002` installs it as an update.
- `scripts/tc002/screen.py [--png file]`: shows what a TC002 with the debug firmware displays.
- `scripts/make_pixel_art.py`: makes the fonts and pictures of the 52x16 display from the pixel art in `scripts/pixel_art/`; the tests check that its output is current.
- `scripts/merge_bins.sh`: merges the build outputs into a single distributable binary, but this is not part of the active day-to-day workflow.

### Release workflow

For releases, follow the canonical procedure in `CONTRIBUTING.md`.

- Use `scripts/release.py [patch|minor|major]`.
- Treat `data/version.txt` as the version source of truth.
- If needed, prepare the upcoming version changelog in `README.md`, but do not manually bump the `Current version` line before running the script.
- After the release tag is pushed, monitor the GitHub Actions workflow `Build and release` and require it to succeed. It publishes the GitHub release and deploys the site.

`platformio.ini` defines the `ulanzi_debug` environment and loads the git-ignored `platformio.local.ini` for machine-specific settings. Copy `platformio.local.ini.example` and define `upload_port` there before using the upload, reset, or monitor scripts.

## Coding Style & Naming Conventions

Follow `.clang-format` for C++ changes: 4-space indentation, no tabs, attached braces, left-aligned pointers, sorted includes, and a line limit of 105 columns. Run `scripts/check_format.sh` after changing C++ files in `src/` or `test/`, and `scripts/check_format.sh --fix` to format them; CI runs the same check on every pull request and push to `main` with clang-format 21.1.8, whose output other versions can differ from in a few lines. Keep layout by hand inside `// clang-format off` / `// clang-format on` only where it carries meaning, such as the one-row-per-line pixel bitmaps in `src/faces/32x8/BGDisplayFaceTextBase.cpp`. Match the existing style before submitting firmware changes.

Write C++ that a developer who does not work in C++ every day can read, as plainly as the firmware was when it was Arduino code:

- Text is `string`, with `to_string`, and lists are `vector` or `list`, as `src/utilities/Common.h` names them, with `min` and `max`. Write `std::` only for what that file does not name, and not for the C functions, such as `floor`, `sin` and `snprintf`.
- Pass values, not references or pointers: strings and small structs by value. Use `&` and `*` only where they are needed: for an object that others keep and use (a font, the data source, a platform object such as the HTTP client), for one too large to copy (the readings, the settings, a JSON document), for one a function fills in or changes, and for C and system functions.
- `const` only on tables and named constants (`const`, not `constexpr`), which keeps them in the TC001's flash instead of its memory, on text as `const char*`, and on a reference that stays. Not on local variables, on parameters passed by value, or after member functions, except in a class whose objects are tables or passed as a `const` reference, such as a font or the readings.
- Named functions instead of lambdas. A lambda only where an interface takes a callback that needs values from around it, as a web route or a thread does. No templates of our own. `auto` is fine.
- `static` for a function, variable or constant that only its file uses, not an unnamed namespace. A class or struct that only its file uses does go in an unnamed namespace, so that one of the same name in another file cannot replace the functions written inside it.
- Plain loops and `if`s, not tables walked with pointers, chained conditional expressions or other compact forms.

Change only the lines a change needs: do not reformat, reindent, rewrap or re-save lines that are otherwise unchanged, in any file type. Every text file has LF line endings, no trailing whitespace, and one newline at the end. Run `scripts/check_whitespace.py` before committing; CI runs it on every pull request and push to `main`, and it fails on any hunk that changes only whitespace or line breaks. A deliberate formatting-only commit, such as applying a formatter, passes only when `.git-blame-ignore-revs` lists it, which a later commit of the same push or pull request can add.

Use the repository's current naming patterns instead of introducing a new scheme:

- Classes and manager types use PascalCase, for example `ServerManager_`, `BGAlarmManager`, and `SettingsManager`.
- Related feature families are grouped by directory and filename prefix, such as `BGSource*` for data providers and `BGDisplayFace*` for display variants.
- Headers and implementation files should stay paired as `Name.h` and `Name.cpp`.
- Settings fields use `snake_case`; keep new persisted configuration names aligned with the existing JSON and settings model.
- Global/shared items are kept explicit in files like `globals.*` and `enums.h`; avoid adding new cross-cutting globals unless there is no cleaner boundary.

For the web UI, keep JavaScript style consistent with the existing files in `web/src/js/`: semicolon-light, mostly `const`/`let`, early returns for small guards, and descriptive function names such as `loadSettings`. Reuse the existing HTML/JS structure instead of introducing new frontend tooling, frameworks or libraries; the page must work on a phone connected to the clock's setup network, with no internet.

## Compatibility and Validation Scope

- Settings survive firmware updates, and going back to the previous version. At boot the saved settings are laid over the firmware's factory settings (`src/settings/SettingsOverlay.h`), at any depth, so a new setting needs only a default in `data/config_initial.json`, and an older version ignores the keys it does not know. A saved list replaces the factory one whole, so a set that the firmware defines, such as the clock faces, must be an object keyed by ID, never a list; lists are for rows the user adds.
- A change the overlay cannot handle, such as a renamed, restructured or reinterpreted setting, gets a new key and a migration step: raise `CONFIG_VERSION` and add the step in `src/settings/SettingsMigration.h`, and do the same in `migrateSettings()` in `web/src/js/schema.js`, which migrates settings files. A step only adds keys. It never removes the old key or changes its meaning, which is what keeps going back working. Beyond that, do not add legacy-setting fallbacks or downgrade compatibility unless explicitly requested.
- Configuration is managed through the provided Web UI. Hand-edited configurations and hostile configuration submissions to `/api/save` are outside the supported workflow. Validate user-editable fields in the UI; avoid duplicating those checks throughout the firmware without a concrete need.
- Keep checks required for normal operational failures, such as failed network requests, unavailable time, missing files, and malformed responses from external services. Keep bounds checks needed for memory safety and existing authentication controls.

## OpenAPI Specification Maintenance

The OpenAPI spec (`openapi.yaml`) documents the supported HTTP API exposed by the clock firmware, including the face and brightness controls. Keep it aligned with route registrations in `src/managers/ServerManager.cpp`, `src/managers/FirmwareUpdateManager.cpp`, and the source-specific handlers in `src/sources/BGSourceApi.cpp` and `src/sources/BGSourceLibreLinkUp.cpp`. Some routes are conditional: `/api/logs` exists only in DEBUG builds, `/api/v1/entries` only when the API glucose source is active, and `/api/llu/patients` only when LibreLinkUp is active. Simulated button routes are not part of the public API.

Keeping this spec in sync with the implementation is important for:

- **Code reviewers** to understand the API surface without running the firmware
- **Automated test generation** that validates endpoint signatures
- **Client developers** building integrations against the clock's API
- **Future refactoring** where the spec can be used as a contract

### Adding a New API Endpoint

1. **Firmware**: Add the handler in `src/managers/ServerManager.cpp` (following the existing patterns for authentication, JSON parsing, error responses)
2. **OpenAPI spec**: Add the new path under the appropriate tag in `openapi.yaml`
3. **Tests**: Add verification tests in `test/test_openapi.mjs` that check:
   - The path and method are documented
   - Request and response details match the handler, including authentication and error behavior
   - Removed or intentionally excluded routes are absent from the spec
4. **Build validation**: Run `scripts/build.sh` to confirm the firmware compiles
5. **Functional testing**: Once flashed, test the endpoint with `curl` or the web UI

**Important**: After adding or removing an endpoint, run the full test suite (`./test/run_tests.sh`). `test/test_openapi.mjs` checks that the spec documents exactly the routes registered in `src/` (except the settings page's files and the captive-portal probes it lists), plus a few details of the face and brightness routes. It does not check methods, request bodies, or responses, and does not validate the OpenAPI document, so review the handlers and schemas directly.

### Removing an API Endpoint

1. **Firmware**: Remove the handler from `src/managers/ServerManager.cpp`
2. **OpenAPI spec**: Remove the path entry from `openapi.yaml`
3. **Tests**: Add or update a test in `test/test_openapi.mjs` asserting that the removed path is absent from the spec
4. **Build validation**: Run `scripts/build.sh` to confirm the firmware compiles without the removed handler

### Keeping the Spec Current

- **Before committing**: Run `./test/run_tests.sh` to ensure all tests pass
- **After firmware changes**: Run `./test/run_tests.sh` and inspect the spec alongside the relevant route registrations. Use an OpenAPI parser/validator when available; the host test suite does not parse or fully validate the YAML.
- **When in doubt**: Compare the documented methods and payloads against the handlers in `src/managers/ServerManager.cpp`, `src/managers/FirmwareUpdateManager.cpp`, and the conditional source-specific registrations in `src/sources/BGSourceApi.cpp` and `src/sources/BGSourceLibreLinkUp.cpp`; account for build- and source-dependent routes.

Note: The spec is written by hand; only its list of paths is checked against the firmware.

## Testing Guidelines

`test/run_tests.sh` runs the host-side tests, which need only `g++`, Node.js and ArduinoJson (the copy PlatformIO installs for a firmware build; without it, the tests that use it are skipped) and also run on every pull request. Tests must exercise the real source rather than a copy of it. There are four kinds:

- `test/host/test_*.cpp` run the whole firmware on the platform in `test/host/`, which is a clock in memory: `Host.h` sets the time, the WiFi networks, the servers' answers, the buttons and the light, and shows what the clock displayed, requested, saved and played. `Firmware.h` starts the clock with given settings and runs its main loop. Time passes only when the firmware waits, so a day takes about a second. Most new tests belong here, also for behavior that spans modules.
- `test/tc002/` runs the parts of `src/platform/tc002/` that need only Linux: the HTTP client and web server, address requests, upload parsing and the choice of firmware.
- `test/test_*.cpp` test single headers of `src/` on their own.
- `test/test_*.mjs` test the web UI's `web/src/js/schema.js` and the OpenAPI specification.

`test/run_tests.sh --firmware [filter]` runs only the first kind, or the tests whose file or name contains the filter. `--coverage` shows how much of `src/` they run, and `--missing` also which lines they do not.

`test/host/test_display.cpp` compares what every face shows with the pictures in `test/golden/display-<display size>.txt`. After a deliberate change of the display, run it with `UPDATE_GOLDEN=1`, check in the settings page's preview that the faces look right, and commit the files: their changed lines name the faces and options that changed. A new face also goes into the list in that test.

A bug fix comes with a test that fails without it.

Host-side tests do not replace hardware testing, above all for `src/platform/tc001/`, which they do not run, and for the hardware parts of `src/platform/tc002/`: firmware changes must be validated by building and testing on a real device before a pull request is created, as described in "Pull request rules" in `CONTRIBUTING.md`. The normal workflow is `scripts/build.sh --upload --monitor`, or `scripts/ota.sh` over WiFi.

Prefer testing against the real data source affected by your change. For display logic, parsing, and update flow, `scripts/ns_emulator.py` can push sample glucose entries into the device API so you can exercise behavior without waiting for live data.

Watch the serial monitor for boot issues, configuration errors, Wi-Fi problems, and source-specific failures. If the device does not restart cleanly after flashing, use `scripts/reset.sh` and retest.

### Testing in the Wokwi simulator

The Wokwi simulator runs the firmware on a simulated ESP32 with the 32x8 matrix, the three buttons, the light sensor, and the buzzer. It does not replace hardware testing.

Coding agents run Wokwi simulations only when the user explicitly asks for them. They are not part of the standard verification sequence: do not run them automatically after a change, before a commit, or before a pull request. Each run is slow and uses the user's Wokwi CI minutes.

- `scripts/wokwi.sh [--no-build] [wokwi-cli options]` builds the `wokwi` PlatformIO environment (`-DWOKWI`), then runs `wokwi-cli` in Wokwi's cloud. It needs `wokwi-cli` and a CI token in `WOKWI_CLI_TOKEN` or the git-ignored `.wokwi_token` file. The `wokwi` build's factory settings are `data/config_initial.json` with `scripts/wokwi_config.json` (Wokwi-GUEST Wi-Fi, "API" data source) laid over it, and the simulated flash starts empty, so the clock starts from them. In VS Code, select the `wokwi` environment and run Build and the custom "Merge Wokwi image" task (or `scripts/merge_bins.sh wokwi`) to make the `merged_firmware.bin` that `wokwi.toml` loads.
- `wokwi-cli` cannot reach the clock over HTTP. The `wokwi` build replaces Improv's serial input with the commands in `src/serial/WokwiConsole.h`: `bg <sgv> [trend] [minutes_ago]`, `clear`, and `screen`, which prints the LED colors.
- Scenarios in `scripts/wokwi_scenarios/` drive a run: `wait-serial`, `write-serial` for those commands, and `set-control` for buttons (`btn_left`, `btn_select`, `btn_right`) and the light sensor (`ldr`). Start from `smoke.yaml`.
- `python3 scripts/wokwi_screen.py <serial log> --ascii` turns the `screen` dumps into PNG files and text, because Wokwi cannot take screenshots of its NeoPixel canvas.
- `--timeout` counts simulated time, and the simulation runs at about half of real-time speed. Run long simulations in the background, and keep timeouts close to what the scenario needs.

## Commit & Pull Request Guidelines

Before committing or opening a pull request, read and follow the introduction, "Pull request rules", "Commit messages", and "Pull request branch permissions" in [`CONTRIBUTING.md`](CONTRIBUTING.md), the canonical source for these rules.

## Configuration Tips

The upload, reset, and monitor scripts resolve the same `upload_port` through `scripts/get_port.sh`. If flashing or monitoring fails on a different machine or after reconnecting the clock, update `upload_port` in `platformio.local.ini` before troubleshooting deeper firmware issues.

Treat `web/src/` as the web UI source and `data/` as the runtime payload built from it. If you change the device-served UI, verify the browser behavior; the UI is part of the firmware, so verify it on hardware with the rebuilt firmware.
