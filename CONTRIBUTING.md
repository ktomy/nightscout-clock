## Do you want to contribute?

Contributions are welcomed. I will look into all the pull requests and will most probably merge yours if it brings additional value to the project. Before creating a pull request, please create a discussion topic or an issue so that we can talk about what you intend to improve and come up with the best way to do it.

### Pull request rules

- Fork `ktomy/nightscout-clock` directly and open your pull request from that fork. Pull requests from a fork of another fork will not be accepted.
- Keep each pull request to a single feature or fix. Pull requests that bundle several features will not be accepted, because a pull request that adds or changes multiple things is hard to review. Split the work into separate pull requests instead.
- Test on a real clock before creating any pull request that changes the firmware, including everything else in that pull request, such as web UI changes. Pull requests with firmware changes that were not tested on hardware will not be accepted. A pull request that changes only the web UI does not need hardware testing.
- Format C++ changes with the repository's `.clang-format`. VS Code formats C++ files on save with it. `scripts/check_format.sh` checks the files in `src/` and `test/`, and `scripts/check_format.sh --fix` formats them. The same check runs on every pull request with clang-format 21.1.8 (`pipx install clang-format==21.1.8`), so a pull request that it fails will not be merged until it is formatted.
- Change only the lines your change needs. Do not reformat, reindent, rewrap or re-save lines you do not otherwise change, and keep LF line endings, no trailing whitespace, and one newline at the end of every file. `scripts/check_whitespace.py` checks this, and the same check runs on every pull request: it fails on any hunk that changes only whitespace or line breaks. The repository's VS Code settings and `.editorconfig` keep files this way. If your editor formats files on save, limit that to C++ files, which `.clang-format` covers.
- State what changed, why it was needed, and how it was tested.
- Include screenshots when the change affects the web UI or display behavior.

### Commit messages

- Every commit must have a short, specific title and a body.
- Use an imperative title that summarizes the change.
- Explain what changed and why in the body.
- Describe the final result, without recounting the conversation, implementation attempts, or sequence of events.
- Do not include testing or validation details in commit messages.

### Pull request branch permissions

Every pull request must allow the project maintainer to rebase its branch onto the latest base branch and push commits directly to it, including fixes and rebased history. Base-branch updates use rebase rather than merge commits.

For pull requests from a personal fork, enable **Allow edits from maintainers** when opening the PR, or enable it on the existing PR page. If the fork contains GitHub Actions workflows, GitHub labels this option **Allow edits and access to secrets by maintainers**. See [GitHub's instructions for allowing maintainer edits](https://docs.github.com/en/pull-requests/how-tos/work-with-forks/allowing-changes-to-a-pull-request-branch-created-from-a-fork). If the option is unavailable, arrange equivalent branch access with the maintainer before requesting review.

### Setting up development environment

My computer is running linux, but you can use Windows or MacOS as well, there are no showstoppers. The only part which is unix-oriented are some additional scripts which help me automate building, testing and monitoring. But in most cases they are not needed.

- Install Visual Studio Code
- Install PlatformIO
  - install python as a PlatformIO dependency
- clone the project using Visual Studio Code
- Install Node.js using the version in `.node-version`: every firmware build builds the settings page, which is part of the firmware. No npm packages are required.
- Firmware builds also find that version under NVM (`NVM_DIR` or `~/.nvm`) when VS Code does not inherit your shell's Node.js path. For other installations, start VS Code from a terminal where `node --version` works.
- Install [Emscripten](https://emscripten.org/docs/getting_started/downloads.html): every firmware build compiles the web UI's clock preview from the display code, and stops without it. Use the version that `node web/emulator/build.mjs --emsdk-version` prints:
  - `git clone https://github.com/emscripten-core/emsdk.git ~/emsdk`
  - `cd ~/emsdk && ./emsdk install <version> && ./emsdk activate <version>` (on Windows, `emsdk.bat`)
  - Firmware builds find it in `~/emsdk`, in the folder set in `EMSDK`, or as `emcc` on `PATH`
- PlatformIO should detect the project
- Configure the serial port for your machine:
  - Copy `platformio.local.ini.example` to `platformio.local.ini`
  - Uncomment the appropriate `upload_port` example and set it to your device
  - Optionally uncomment `monitor_port` for PlatformIO's native serial monitor
  - Find available ports with `pio device list`; prefer a stable `/dev/serial/by-id/` path on Linux
  - `platformio.local.ini` is ignored by Git and overrides the shared settings in `platformio.ini`
- Configure your clock's address for the scripts that call its API, such as `scripts/ns_emulator.py` and `scripts/import_readings.py`:
  - Create a `.local_clock_ip` file in the repository root holding the clock's IP address or hostname: `echo 192.168.1.50 > .local_clock_ip`
  - The clock shows its address when it starts
  - `.local_clock_ip` is ignored by Git. Without it, these scripts stop with an error unless you pass `--url`
- You should be able to see PlatformIO tab in the sidebar
  - Select `ulanzi_debug` -> `General` -> `Build`
  - Connect the clock to the USB port of your computer
  - `ulanzi_debug` -> `General` -> `Upload and monitor`
  - A clock with version 1.3.5 or earlier has an older flash layout: install it once with `scripts/build.sh --all --upload`, which also writes the bootloader and partition table
  - Later, `scripts/ota.sh` installs your build over WiFi, without the cable
- If you are lucky enough, the clock should restart and run your local version of NSClock
- You should be able to see the debug output in the VS Code terminal
- If something goes wrong and you are stuck, feel free to start a [discussion](https://github.com/ktomy/nightscout-clock/discussions)

### Adding a clock face

Register the face instance, label, and a unique, stable snake_case ID (for example,
`big_text`) together in `FaceSet::create()` in `src/faces/32x8/FaceSet.cpp`, and its version for the
Ulanzi TC002's display in `src/faces/52x16/FaceSet.cpp`. Add the same ID to `FACES` in
`web/src/js/schema.js`, and use it in `FACE_DRAWERS` if the face has settings. Keep
both lists in the intended navigation/display order. IDs do not depend on that
order; no numeric ID allocation or face-count update is needed. Configuration
stores these IDs in `default_face`, `faces`, and schedule rows.

Add an entry for the face to `faces` in `data/config_initial.json`, with `active` and
the factory values of the face's own settings. Existing clocks get this entry when they
are updated, so `"active": false` adds the face without it appearing on anyone's clock.

Add the ID to `FACES` in `test/host/test_display.cpp` too, and run
`UPDATE_GOLDEN=1 test/run_tests.sh --firmware test_display` to record what the face shows.

The browser face simulator and the settings page's preview both come from `data/clockemu.js.gz`,
which every firmware build compiles from the faces; see below.

### Updating the web UI screenshots

The web UI source is in `web/src/`, including the original icon and timezone JSON in
`web/src/assets/`. PlatformIO generates the compressed files in `data/` before every firmware
build, and the firmware embeds them.

The generated `.gz` files are ignored by Git. Commit changes to their sources, not the
compressed outputs. Run `node web/build.mjs` to generate assets without building the firmware.

The web UI's clock preview runs the display code as `data/clockemu.js.gz`, which is also ignored
by Git. Firmware builds compile it with Emscripten from `src/` before the web assets,
and skip the compile when nothing it uses has changed. To build it without building the firmware, run
`node web/emulator/build.mjs`; it uses the ArduinoJson that PlatformIO installed for `ulanzi_debug` or `ulanzi`.

The README's clock face pictures are rendered by that preview, not photographed. After adding or
changing a face, build the preview and run `node scripts/render_faces.mjs`: it saves every face as
`docs/images/faces/<face id>.png` (with `--clock tc002`, after building that preview with the same
option, as `docs/images/faces-tc002/<face id>.png`), each showing the same sample reading and time, and stops if the
firmware's faces and `FACES` in `web/src/js/schema.js` differ. `--face <id>` renders one face only.
A new face also needs a section, with its picture, under "Clockfaces" in the README.

`scripts/screenshot_web_ui.py` renders the current `data/` web UI in headless Chromium
and saves a full-page PNG of the Display tab to `docs/images/web-ui.png`.
With `--all-tabs`, it also saves `web-ui-glucose.png`, `web-ui-alarms.png`, and
`web-ui-system.png` in the same directory. All four images are used in the README.
It regenerates the web assets first, so it also works from a clean checkout.
It uses factory defaults plus sample WiFi, Nightscout, and status data. No clock or
running web server is needed, and rendering makes no external network requests.
The current checkout's version is also used as the simulated latest version.
The initial viewport is 1440 by 900 pixels, a desktop screen. For capture, its
height expands to the full page so fixed save controls sit below the settings.

Install the screenshot dependencies once (Python 3.9 or newer):

```sh
python3 -m venv /tmp/nsclock-screenshot-venv
/tmp/nsclock-screenshot-venv/bin/python -m pip install playwright
/tmp/nsclock-screenshot-venv/bin/python -m playwright install chromium
```

Then regenerate all README screenshots after changing the UI:

```sh
/tmp/nsclock-screenshot-venv/bin/python scripts/screenshot_web_ui.py --all-tabs
```

Use `--output /tmp/web-ui.png` for a preview, or `--width 390 --height 844` for a
phone viewport. With `--all-tabs`, `--output` sets the base filename for the set;
the other tabs append `-glucose`, `-alarms`, or `-system` before `.png`.
Omit `--all-tabs` to capture only Display. Each image includes the full page. To use an existing
Chrome/Chromium installation instead of downloading Chromium, pass
`--browser /path/to/chrome`. Commit the regenerated README images with relevant UI changes.

### Release procedure

Use `scripts/release.py` for `patch`, `minor`, and `major` releases.

- Treat `data/version.txt` as the source of truth for the current version. The next version is calculated from that file.
- Make sure all intended release changes are already committed before starting the release, except pending changelog edits in `README.md`.
- Check whether `README.md` already contains changelog information for the upcoming version.
- If the changelog is not updated yet, add the release notes for the upcoming version to `README.md`, but do not manually change the `Current version` line.
- Run `scripts/release.py patch`, `scripts/release.py minor`, or `scripts/release.py major`.
- The script requires `main` to track `origin/main`, permits only pending `README.md` changelog edits, and fast-forward pulls before changing release metadata.
- The script exits on any failed Git operation and atomically pushes the release commit with only its release tag, so neither remote ref is updated if the push is rejected.
- After the tag is pushed, monitor the tag-triggered GitHub Actions workflow `Build and release`. It publishes the GitHub release with the firmware and deploys https://nsclock.app/ with it. The release is not complete until that workflow succeeds.
- To rebuild and republish an existing release, run `Build and release` from **Actions** with its tag, for example `v-1.3.1`. Site changes on `main` deploy by themselves through `Deploy site`, with the firmware of the current release.
