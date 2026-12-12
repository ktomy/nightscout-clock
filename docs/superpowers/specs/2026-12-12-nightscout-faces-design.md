# Sensor, pump, and IoB/CoB clock faces

Status: approved by the owner on 2026-12-12.

Entries marked **(proposed)** are the designer's choices. Everything else was asked for or agreed to by
the owner.

## Intent

People who use the clock with Nightscout often wear a pump and a sensor, and Nightscout already knows
how old the sensor and cannula are, how full the batteries are, and how much insulin and carbs are
active. Three new faces put that on the clock, as extra stops in a face rotation.

They are for the product's customers, not for one person's setup, so every value can be missing.
The project turned IoB and CoB down in its early days (issue #17). It now has enough faces and features
for them to be worth adding.

## Goals

- Three faces: sensor, pump, and IoB with CoB.
- The Nightscout source reads a few more values next to the readings, at a small, fixed cost in memory.
- The faces are off until someone turns them on, on new clocks and on clocks that update.

## Non-goals

- Faces that appear or disappear with the data source. The three are in the list for everyone.
- Storing lists of device statuses or treatments.
- Calculating IoB, CoB, or limits on the clock.
- Alarms for sensor age, pump age, or batteries.
- Filling these values from other sources, although the structure leaves room for it.
- New HTTP API endpoints or fields, and pump reservoir.

## What would make this a failure

- A problem with the extra request delays or breaks glucose readings, shows an error on the display, or
  counts toward the WiFi reconnect.
- Free memory falls noticeably on clocks that do not use the faces.
- Someone's rotation changes because they updated.

## Approaches

| | How | Trade-off |
|---|---|---|
| **A (chosen)** | Ask Nightscout for its calculated values, `/api/v2/properties` | One request; the numbers match the customer's Nightscout page; IoB and CoB also work without a looping app. Each value needs its Nightscout plugin enabled. |
| B | Read the latest device status and search the treatments, then calculate on the clock | Works without the plugins. Several requests, separate parsing for each looping app, and no IoB or CoB unless the app uploads them. |
| C | A, with B for missing values | Covers the most customers, with the most code. |

The owner chose A to keep calculations off the clock.

## The faces

The panel is 32x8 and text uses the medium font. The owner chose the "icon, age and battery bar" layout
from mockups. Registered after `battery_uptime`, in this order **(IDs and names proposed)**:

| ID | Name | Shows |
|---|---|---|
| `sensor` | Sensor age and uploader battery | Icon, sensor age, battery bar |
| `pump` | Pump age and battery | Icon, cannula or insulin age, battery bar |
| `iob_cob` | IoB and CoB | Insulin icon and units, carbs icon and grams |

### Sensor and pump

- Icon at the top left, from x 0, y 0.
- Age from x 10, baseline 6 (pixel rows 1 to 5).
- Battery bar in row 7, x 8 to 31: 24 pixels, the filled part proportional to the percentage and at least
  one pixel, the rest gray.

Icons (`w` white, `g` green, `c` cyan):

```
Sensor     Pump
..www..    wwwwww.
.wwwww.    wccccw.
ww...ww    wccccw.
ww.g.ww    wwwwww.
ww...ww    w.ww.w.
.wwwww.    wwwwww.
..www..
```

### IoB and CoB

Both icons are 3x5, in rows 1 to 5. Insulin is at x 0 with its number from x 4. Carbs are right-aligned:
the number ends at x 31 and the icon sits just left of it. Numbers are white.

```
Insulin (cyan)   Carbs (yellow)
.#.              #.#
.#.              ###
###              .#.
###              .#.
.#.              .#.
```

### Values

- **Pump age:** the cannula age if Nightscout has one, otherwise the insulin age.
- **Age:** whole hours below a day (`14h`), days and hours below ten days (`4d1h`), whole days from then on
  (`14d`). It is worked out from the date of the change, so it keeps counting between requests.
- **IoB:** one decimal (`2.1`, `-0.4`), and none once that rounds to 10 or more, either way
  (9.95 shows `10`). Never `-0.0`.
- **CoB:** whole grams.
- **Missing number:** `-`, in the old-data color **(color proposed)**.
- **Missing battery:** no bar at all, not even the gray part. Patch pumps have no battery to report.
- **Pump battery in volts:** a full bar; only its color says how it is doing.
- **Uploader battery in volts only** (very old uploaders): treated as missing **(proposed)**.

### Colors

Nightscout compares each value with the limits the customer set there and returns a level, whether or not
its alarms are on. The clock only maps it:

| Nightscout level | Age | Battery bar |
|---|---|---|
| none, or info (0) | white | in-range color, green by default |
| warning (1) | low color, yellow by default | the same |
| urgent (2) | urgent low color, red by default | the same |

Using the customer's own range colors follows the Battery and uptime face **(proposed)**.

Nightscout's default sensor limits fit a 7-day sensor, so a longer-lasting sensor shows red from day 7
until the customer changes `SAGE_WARN` and `SAGE_URGENT` there. This matches their Nightscout page; the
settings page mentions it.

### Behavior

- All three show without glucose readings too, and redraw every minute.
- Glucose alarms sound as usual while they show.
- When the last successful request is older than the old-data limit that applies to glucose, the numbers
  and bars take the old-data color. Icons keep theirs.
- With another data source, or the simplified API, which lacks the endpoint, the faces show dashes.

## Getting the values

### Where they live

A small fixed-size structure, a few dozen bytes without strings, holds the latest values: dates of the
sensor, cannula, and insulin changes with their levels, both batteries with theirs, IoB, CoB, and the time
of the last successful request. Each value can be absent.

The base `BGSource` offers it, empty by default, and `BGSourceManager` passes it on, so the faces never ask
which source is active. `BGSourceNightscout` fills it. All of this happens on the main loop.

### The request

`GET <nightscout_url>api/v2/properties/iob,cob,upbat,pump,sage,cage,iage`, with the same `api-secret`
header as the readings. Fields used:

| Value | Field |
|---|---|
| IoB, CoB | `iob.iob`, `cob.cob` |
| Uploader battery | `upbat.min.battery` (percent), `upbat.min.notification` (level, absent when fine) |
| Pump battery | `pump.data.battery.value`, `.unit` (`percent` or `volts`), `.level` |
| Sensor | `sage[sage.min]`, where `sage.min` is `Sensor Start` or `Sensor Change`: `.found`, `.treatmentDate` (ms), `.level` |
| Cannula, insulin | `cage` and `iage`: `.found`, `.treatmentDate` (ms), `.level` |

A property is missing when its plugin is off. A successful response replaces all the values, so one that
Nightscout no longer has becomes a dash.

### When

- Only while at least one of the three faces is active, or one is on the display because `/api/face` asked
  for it.
- Only after a readings request that succeeded, and at most once every 5 minutes, failures included. The
  first one follows the first successful readings request.
- Never with the simplified API.

### Failures

A failed request keeps the previous values and is logged in debug builds. It does not change the source's
status, show an error, count in `failedAttempts`, or affect the readings just received. A site that requires
a token with permission to read treatments answers 401, which is a failure like any other.

### Memory

One Loop site answered with 4 KB. Other looping apps may send much more, because `pump` carries the whole
device status, including predictions. The response must therefore be parsed from the stream through a
filter that keeps only the fields above, never read into a `String`. It must work with chunked responses;
the CareLink source does this with HTTP/1.0, which costs a new TLS handshake for the next request.

## Off by default

A clock saves the list of faces that are off (`inactive_faces`), and that list replaces the factory one, so
a new face comes up switched on after an update. The comment in `schema.js` describes this as intended, and
it stays the rule for other faces.

- **New clocks:** the three IDs go in `inactive_faces` in `data/config_initial.json`.
- **Clocks that update:** a new marker setting exists in the factory settings. When the saved settings have
  no marker, the three IDs are added to the list as the settings are read. From the first save the marker
  is stored with them, so a face the customer turns on stays on.
- **Settings file from an earlier version,** loaded in the settings page: a file without the marker leaves
  the three faces as they are on the clock **(proposed)**.

Going back to an earlier version and then updating again is not handled.

## Settings page, preview, and documentation

- The faces are in the Clock faces list for everyone. While any of them is active, a note in that card says
  they need Nightscout as the data source and which plugins to add to Nightscout's `ENABLE` setting:
  `sage` for the sensor; `cage` or `iage`, and `pump`, for the pump; `iob` and `cob`. Uploader battery is on
  by default. It also mentions the sensor limits. No new user settings.
- The preview, the simulator on the site, and `scripts/render_faces.mjs` use fixed sample values with ages
  relative to the preview's clock **(proposed values:** sensor 4d1h and 80%, pump 2d5h and 64%, IoB 2.1,
  CoB 30**)**. The preview replaces `BGSourceManager.h`, so its replacement provides them.
- README: the three faces with rendered pictures, the face count, and the sentence about which faces are
  off by default.
- `openapi.yaml`: the marker setting joins the settings it describes. No routes change.

## Constraints

- Work happens on the `nightscout-faces` branch, in its own worktree, started from `main`. The
  `general-optimisations` branch also changes the Nightscout source, so expect a small conflict when the
  second of the two is merged.
- The repository's rules in `AGENTS.md` and `CONTRIBUTING.md` apply, including formatting, whitespace, and
  commit messages.

## Testing

- Host tests for an Arduino-free header: age, IoB, and CoB text, with the edges (23 h to 1 day, 9d23h to
  10d, 9.95 units, small negative IoB), bar length, level to color choice, and cannula before insulin.
- Schema tests: factory settings have the three faces off, and an older settings file does not turn them on.
- The step for existing clocks, with and without the marker.
- The longest values fit: `9d23h`, IoB `12` with CoB `120`, IoB `-0.4` with CoB `12`.
- On a real clock with Nightscout: the faces against the Nightscout page, free memory before and after the
  request, and readings continuing when the properties request fails. Flashing a clock is the owner's call.

## Left to the builder

Names of the structure, its header, and the marker setting; whether the three faces share a base class;
how the source learns that one of the faces is in use; how chunked responses are handled, within the
memory rule above; and the exact wording of the settings page's note.
