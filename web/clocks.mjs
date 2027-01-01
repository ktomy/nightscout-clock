// The clocks the settings page is built for, and what it needs to know about each. The page takes the
// values as the constant CLOCK, and the preview is compiled with the faces for the display's size.
import fs from "node:fs"
import path from "node:path"

export const CLOCKS = {
    tc001: {
        name: "Ulanzi TC001",
        width: 32,
        height: 8,
        lightSensor: true,
        knob: false,
        // What follows "NSCLOCK-" in the text that marks a firmware file (FirmwareUpdateManager.cpp).
        firmwareFamily: "OTA",
        // The largest firmware a slot holds (partitions.csv), and where it goes in flash, which names it
        // among a manifest's files.
        firmwareBytes: 0x1F0000,
        firmwareOffset: 0x10000,
        manifests: { release: "https://nsclock.app/manifest.json", debug: "https://nsclock.app/debug/manifest-debug.json" },
    },
    tc002: {
        name: "Ulanzi TC002",
        width: 52,
        height: 16,
        lightSensor: false,
        knob: true,
        firmwareFamily: "TC002",
        // src/platform/tc002/FirmwareSlots.cpp
        firmwareBytes: 0x300000,
        firmwareOffset: 0,
        manifests: { release: "https://nsclock.app/tc002/manifest.json", debug: "https://nsclock.app/tc002/manifest-debug.json" },
    },
}

/**
 * The factory settings of a clock: data/config_initial.json, with the clock's own values laid over it.
 * @param {string} dataDir - The repository's data folder.
 * @param {string} id - The clock, a key of CLOCKS.
 * @returns {object}
 */
export function factorySettings(dataDir, id) {
    const settings = JSON.parse(fs.readFileSync(path.join(dataDir, "config_initial.json"), "utf8"))
    const own = path.join(dataDir, `config_${id}.json`)
    return fs.existsSync(own) ? { ...settings, ...JSON.parse(fs.readFileSync(own, "utf8")) } : settings
}

/**
 * The clock named by --clock on the command line, tc001 by default, and the folder of its built files.
 * @param {string} dataDir - The repository's data folder.
 * @returns {{ id: string, clock: object, outDir: string }}
 */
export function chosenClock(dataDir) {
    const at = process.argv.indexOf("--clock")
    const id = at >= 0 ? process.argv[at + 1] : "tc001"
    const clock = CLOCKS[id]
    if (!clock) throw new Error(`--clock takes one of: ${Object.keys(CLOCKS).join(", ")}`)
    return { id, clock, outDir: id === "tc001" ? dataDir : `${dataDir}/${id}` }
}
