# Nightscout Clock on the Ulanzi TC002

## Why

The Ulanzi TC002 has a larger display than the TC001, a knob and a speaker, and costs about the same. The
[Arduino-free core](2026-12-13-arduino-free-core-design.md) was made so that the clock can move to it.

## Goals

- All 19 faces, designed for 52x16 LEDs rather than scaled: in fonts made for this resolution, with lines
  one pixel thin.
- The knob changes the brightness; the left and right buttons change the face.
- The same settings page, showing what this clock has, and WiFi set up through it.
- An installation that customers can do, updates from the settings page, and a way back to Ulanzi's firmware.
- The TC001 behaves as before.

## Not included

- A second look for the faces, with more on them than on the TC001.
- Using the clock's microphone.
- Installing from a USB stick or from the browser.

## Approaches considered

1. **A fourth implementation of `src/platform/`, and the shared code otherwise (chosen).** Fixes and new data
   sources reach both clocks.
2. **A firmware of its own.** Free of the TC001's limits, but everything would have to be written twice.
3. **An application for Ulanzi's firmware, or a computer that sends pictures to it.** Simple to install, but
   alarms, buttons and the settings page are out of reach, or depend on a second device.

For the installation:

1. **Over WiFi, with a script (chosen).** Ulanzi's firmware has ADB open in the network. No cable, stick or
   other tool is needed, and the clock can keep a copy of Ulanzi's firmware.
2. **An update file on a USB stick.** The format is the manufacturer's, and the stick replaces the whole
   firmware without a copy. It stays the last resort.
3. **Files in the data partition next to Ulanzi's firmware.** The firmware loads its program only from the
   resource partition, so nothing there would start at power-on.

## Display

- `src/faces/52x16/` has its own `FaceSet`, as `FaceSet.h` intends. IDs, settings and behavior are those of
  the TC001, so a settings file moves between the clocks.
- Every pixel is lit or dark, as LEDs show it. The fonts were made for screens of this resolution: Terminus
  Font bold in 10, 12 and 15 rows for values, the 15 drawn a column and a row bolder for Big text, and
  Nicety, a ZX Spectrum font, in 7 rows for text, changes and times. Smoothed outlines were tried first: at this size they look blurred and scaled. The arrows,
  icons, smileys and pictures are drawn for this display. All of them are text files in
  `scripts/pixel_art/`; `scripts/make_pixel_art.py` makes the code from them, and the tests check that it
  is current.
- What matters most is largest: the reading, then the change or the time, then the trend arrow, and the
  age least, as one row of dashes along the bottom edge under the reading, or of dots under the arrow
  where the reading reaches that edge. A reading takes the largest font it fits in, and the arrow the size
  made for that font, so both have the same middle.
- The graphs give in range five eighths of their height, and the ranges above and below the rest, so the
  line, one pixel thin, has room where it usually is. Graph and BG has two rows: the reading, arrow and
  change, and the graph under them.
- Where the TC001 cannot fit a value, this display has room. Where it is still short, as with hours, minutes
  and seconds, the seconds are small.

## Platform

| | |
|---|---|
| Start | The system loads a library from the resource partition. Ours, `Launcher.cpp`, chooses the firmware and replaces the process with it |
| Firmware | The installed one in the resource partition, and two slots for updates in the data partition. Each ends with its SHA-256 |
| New firmware | Runs on trial until it has worked for a minute; otherwise the one before starts |
| Crashes | After 5 starts without a minute of work the installed firmware starts, after 10 only WiFi, so that the installer still works |
| Settings | A JSON file in the data partition, written anew and renamed |
| WiFi | The system's driver, wpa_supplicant, hostapd and dnsmasq; our own DHCP client, as the system has none |
| TLS | Mbed TLS, linked in: the system's OpenSSL is built without elliptic curves and TLS 1.2 |
| Certificates | Not checked, as on the TC001 |

**WiFi.** The chip has one radio. While the station is in a network, hostapd cannot open the setup network on
another channel: it fails, or the network shows but nobody can join. So opening the setup network first ends
every connection and restarts the chip, and the station stays out of networks until the clock restarts.

**Installation.** `install.py` sends the firmware to the clock, which writes the resource partition itself:
the network can fail in the middle without harm. The part that writes detaches from the connection first. The
8 MB partition holds our 1 MB image at its start and a copy of Ulanzi's from the middle. The copy is written
and checked before anything is replaced, and replaced only when Ulanzi's firmware is what is running.

## Changes to the shared code

- `Buttons::takeKnobSteps()`, 0 on the TC001.
- `web/clocks.mjs` tells the settings page and the preview which clock they are built for. The page hides
  automatic brightness without a light sensor.
- Each firmware file names its clock, and the page and the clock refuse one for the other.

## Risks

- Power lost in the seconds while the resource partition is written leaves a clock that does not start. Updates
  do not touch that partition.
- ADB stays open in the network, as in Ulanzi's firmware. Closing it would remove the way back.
- Another version of Ulanzi's hardware or system can differ. The installer checks the device and the flash
  layout, and refuses others.

## Verification

- The host tests run the firmware with both display sizes, and compare every face with recorded pictures.
- `test/tc002/` runs the platform's parts that need only Linux, with the address and undefined-behavior
  sanitizers.
- On a clock: installation, restoring and installing again; updates, going back and a crashing update; factory
  reset and the setup network; data sources; the knob and buttons.
