# Face settings in one `faces` object, and settings migrations

Status: approved, 2026-12-12

## Why

Settings now survive firmware updates: at boot the saved settings are laid over the factory settings
(`src/SettingsOverlay.h`). Objects merge key by key, but a saved list replaces the factory one. `inactive_faces` is
a list of the faces switched off, so a face added in a new version is missing from every saved list and starts
active. We want to add faces that start switched off on existing clocks too.

## Goals

- A new face needs one entry in `data/config_initial.json`, and starts on or off as that entry says, on new and
  existing clocks.
- Everything about one face is in one place: whether it is active, and its own settings.
- After the update, every existing clock has the same active faces and looks the same as before.
- Later changes that the overlay cannot handle have one place to go.

Not goals: converting the other lists, and migrating settings down to an older version. `face_schedule` and the four `alarm_*_alert_windows` hold rows the user adds, so replacing them whole is right.

## Format

`faces` replaces `inactive_faces` and the six `face_*` blocks in the factory settings. It is an object keyed by face
ID, with an entry for every face:

```json
"default_face": "big_text",
"faces": {
    "simple": { "active": false },
    "big_text": { "active": true, "early_stale_color": "off", "early_stale_minutes": 6, "age_dots": "on" },
    "unicorn": { "active": true, "mane": "moving", "speed": "normal", "flow": "down" },
    "race_car": { "active": false, "speed": "normal" },
    "dragon": { "active": false, "speed": "normal" },
    "simple_dark": { "active": false, "value_color": "white" },
    "big_text_dark": { "active": false, "value_color": "white", "age_dots": "off" }
}
```

(The other nine faces have only `active`.) The factory values stay as they are today.

- Properties of a face are inside `faces`; choices between faces stay at the top level: `default_face`,
  `face_schedule*` and `face_cycle_*`.
- Display names stay in the firmware and the web UI, not in the settings.
- `value_color`, until now shared by the two dark faces, becomes a separate setting of each.
- A face with no entry or no `active` value is inactive.

## Settings version and migration

`config_version` is a whole number, the version of the settings format, not of the firmware. It goes up by one in
the commit that adds a migration step, so most releases do not change it.

- Every save writes the running firmware's number. All saves go through `trySaveJsonAsSettings()`, so it is set there,
  after running the steps on what is being saved: a settings page left open during the update posts the old format.
- Migrating sets the number too, so a backup downloaded before the first save is not migrated again.
- Settings without it were saved by 1.5.0 or earlier and count as version 0.
- It is read from the saved settings before the overlay, and is not in `data/config_initial.json`: an old config must
  never take the current number from the factory settings.

At boot: read the saved settings, migrate them, lay them over the factory settings. `migrateSettings(saved, version)`
runs each step from the saved version to the current one, in order. A step may add keys. It never changes the meaning
of an existing key and never removes one, which is what makes going back safe. Settings from a newer version are left
as they are.

Most changes need no step: a new setting, or a new item in an object keyed by ID, only needs its factory value.

## Step 1: face settings

Version 0 to 1 builds `faces` from the old keys:

- For each of the 16 faces in 1.5.0, a fixed list: `active` is true unless `inactive_faces` names the face. If the
  saved settings have no `inactive_faces`, no `active` is written and the factory values apply, as they do today.
- Numeric face IDs from 1.0.0 are read as they are now.
- Each saved `face_*` block is copied into its face's entry. `face_simple_dark.value_color` is copied to both
  `simple_dark` and `big_text_dark`.
- Anything missing takes its factory value from the overlay.

Migration changes the settings in memory. They are stored in the new format at the next save, by the user or by
the firmware itself (WiFi setup, LibreLinkUp, CareLink).

The old keys are left in the saved settings, and only this step reads them.

## Going back to an older version

There is no migration down. The older firmware is the one running after going back, and it cannot contain steps for a
format made after it; after a crash, the newer firmware gets no chance to run them either. The old keys do that job.

- A converted clock shows the face selection and face settings from before the conversion. Face changes made in the
  older version are not carried over when it is updated again.
- A clock first set up on the new version has no old keys, so an older version shows its own factory selection.
- Saving must update `faces` in place, so that entries and settings of a newer version are kept.
- An older version that knows `config_version` writes its own, lower number when it saves. The steps after it then run
  again at the next update, so a step must give a sensible result on settings it has already migrated.

## Web UI

- The face gallery, default face, schedule, validation and face settings read and write `faces`. The form controls
  need to reach settings two levels deep.
- Simple (dark) and Big text (dark) each get their own drawer with a number color. The color checks run for each
  face that is active, and their messages name the face.
- Loading a settings file runs the same steps in JavaScript, from the file's `config_version`, which is never copied
  into the clock's settings. A file is applied face by face: an unknown face is ignored, and a bad value keeps the
  clock's settings for that face only.

## Also affected

- `web/simulator/simulator.js`, `scripts/render_faces.mjs` and `www/index.html` activate every face with
  `inactive_faces: []`. The home page is deployed from `main` with the latest release's firmware and factory
  settings, so until the next release it must work with both formats.
- `openapi.yaml`: the settings schema.
- `CONTRIBUTING.md`, "Adding a clock face": the factory entry is a required step.
- `AGENTS.md`, "Compatibility and Validation Scope": sets the firmware defines are objects keyed by ID, never lists;
  a changed meaning gets a new key and a migration step, and the old key stays.

## Tests

- Firmware conversion, as an Arduino-free header in `src/`: a 1.5.0 config, numeric IDs, missing `inactive_faces`,
  missing blocks, both dark colors, and a new face that is off in the factory settings staying off after migration
  and overlay.
- Migration: no version counts as 0, current and newer settings are left as they are, and running step 1 twice gives
  the same result.
- The same cases for the JavaScript conversion in `test/test_schema.mjs`, plus loading old files, unknown faces and
  bad values.
- The factory settings have an entry for exactly the faces in `FACES`.
- On a clock: update from 1.5.0 with a changed selection and face settings, then go back.

The firmware tests need ArduinoJson, which the host tests do not use today. `test/run_tests.sh` will use the copy
PlatformIO installed, and the CI test job will fetch the same version.

## Approaches considered

- **`faces` keyed by ID (chosen).** One conversion; after it, faces follow the same rule as every other setting.
- **`faces` as a list of objects.** The saved list would replace the factory one, the problem we have now.
- **`face_active` map, leaving the `face_*` blocks.** A smaller change, but a face's settings stay in two places.
- **`active` only in new faces' blocks.** No conversion, but two ways to store the same thing permanently.
- **Only migration steps, keeping `inactive_faces`.** Every new face that starts off would need a step.
- **The firmware version as `config_version`.** Builds made between releases carry the last release's number, so 1.5.0
  could mean either format.
- **Migration steps up and down.** See "Going back to an older version".
- **`default` flag on each face.** A new factory default would give existing clocks two defaults.
