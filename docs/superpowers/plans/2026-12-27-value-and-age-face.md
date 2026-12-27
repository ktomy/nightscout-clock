# Value and Age Face Implementation Plan

**Goal:** Show how many minutes ago the sensor measured the value on the display, as a number, and mark a
reading as old after 15 minutes instead of 20.

**Why:** The age bars stop at five minutes and only change color after that, so readings of 6 and 19 minutes
look the same.

**Architecture:** A new face, `value_and_age`, reuses the trend dots and age bars the other faces
share. The age text lives in an Arduino-free header with host tests. No new setting, request or route.

## Behavior

| Age of the reading | Age text | Color of the age and the bars | Value and trend |
|---|---|---|---|
| Under 6 minutes | `0'` to `5'` | White, bars green | Glucose color, trend dots |
| 6 to 15 minutes | `6'` to `15'` | Yellow | Glucose color, trend dots |
| Over 15 minutes | `15'` to `59'`, `1h`, `1d` | Old-data color | Old-data color, no trend |

- The age counts from the sensor's measurement, not from the clock's last request.
- It rounds down. A reading up to 5 minutes ahead of the clock is `0'`; further ahead, the clock does not know
  the time and shows `?`.
- The face redraws every second, because the minute changes at the reading's own second, not at :00.

## Layout

32 x 8 LEDs. The value is the largest thing on the panel:

- Value: bold digits of 6 x 7 LEDs from `src/TallText.h`, ending at column 17. Three digits without a 1 take
  20 columns and end at column 19. The large font's three digits take 23, too many beside an age.
- Age: medium font, digits of 3 x 5 LEDs, ending at column 29. The minute sign `'` takes one column where an
  `M` takes five.
- Trend: the colored dots of the Glucose graph and value face, in column 31. An arrow takes five columns.
- Age dots: the bottom row of columns 21 to 29.

`src/ValueAndAgeLayout.h` places them, and its test tries every value with every age. In mg/dL everything
fits. In mmol/L, from 20.0, a two-digit age loses its `'`, and an age of 10 hours or more shows as `--`.

## Decisions

- **A new face, not a change to Value and delta,** so the delta stays available with the arrow buttons.
- **Off in the factory settings,** as `CONTRIBUTING.md` asks of new faces. Turn it on in the Clock faces card.
- **Always a number.** At the sensor's limits the other faces show LOW and HIGH; this one shows the reading as
  received, such as 39 or 401, in its urgent color.
- **15 minutes is the default for every face.** The **Show data as old after** setting still overrides it.
- **High and low alarms keep their 20 minutes.** They used the same limit, so lowering it would have silenced
  a low alarm 5 minutes sooner when the signal drops. The custom setting still applies to both, as before.
- **Big text's "Late after 15 min" color now needs a longer custom time,** since late must come before old.
  The settings page already checks this and says what to change.

- **Wide digits and trend dots.** The first version had digits of 4 x 7 LEDs and an arrow. They looked
  stretched, so the value got the arrow's space.

## Tasks

### Task 1: Mark readings as old after 15 minutes

- [x] `src/Settings.h`, `src/SettingsManager.cpp`: default of 15, and a separate alarm limit of 20.
- [x] `src/BGAlarmManager.cpp`: use the alarm limit.
- [x] `web/src/js/schema.js`, `web/src/js/cards.js`, `data/config_initial.json`: the same default.
- [x] `README.md`: the new time.

### Task 2: Add the face

- [x] `src/ReadingAgeText.h`, `test/test_reading_age_text.cpp`: the age text and its tests.
- [x] `src/TallText.h`, `test/test_tall_text.cpp`: the value's digits, and that every reading fits.
- [x] `src/ValueAndAgeLayout.h`, `test/test_value_and_age_layout.cpp`: where the parts go.
- [x] `src/BGDisplayFaceWithAge.{h,cpp}`: `getAgeColor()`, shared by the bars and the number.
- [x] `src/BGDisplayFaceValueAndAge.{h,cpp}`: the face.
- [x] `src/BGDisplayManager.{h,cpp}`, `web/src/js/schema.js`, `data/config_initial.json`: register it.
- [x] `README.md`, `docs/images/faces/value_and_age.png`, `www/index.html`: document it.

### Task 3: Check it on a clock

- [ ] Build with `scripts/build.sh` and install with `scripts/ota.sh` or `scripts/build.sh --upload`.
- [ ] Turn the face on, and compare the age with the data source's own app.
- [ ] Cut the clock's data for over 15 minutes: the value turns to the old-data color and the trend dots go out.
- [ ] With a low alarm on, check that it still repeats between 15 and 20 minutes.
