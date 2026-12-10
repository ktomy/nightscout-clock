// Page start-up, the header, login, and Save.

// Start the settings page and connect API responses, form changes, and DOM updates.
// Own the header, authentication screens, save/restart flow, and firmware update check.

/**
 * Set the page lifecycle state on the body so styling and event handlers can distinguish loading or locked UI.
 * @param {string} state - Page state such as loading, ready, locked, or error.
 * @returns {void}
 */
function setState(state) { document.body.dataset.state = state }

// ---------- header ----------
// A name tells several clocks in one home apart; without one the page keeps its default heading.
function renderName() {
    const name = form.get("clock_name") || "Nightscout clock"
    $("#clock_title").textContent = name
    document.title = name
}

function editName(open) {
    $("#title_row").hidden = open
    $("#rename_box").hidden = !open
}

function wireName() {
    const input = $("#clock_name")
    $("#rename").addEventListener("click", () => {
        input.value = form.get("clock_name") || ""
        editName(true)
        input.focus()
    })
    input.addEventListener("input", () => {
        form.set("clock_name", input.value.trim())
        form.touch("clock_name")
        renderName()
    })
    const done = () => (form.errors.clock_name ? input.focus() : editName(false))
    $("#rename_done").addEventListener("click", done)
    input.addEventListener("keydown", e => { if (e.key === "Enter") { e.preventDefault(); done() } })
}

// ---------- header ----------
/**
 * ---------- header ----------
 * Update a header status badge by changing its dot class and displayed value.
 * @param {string} id - Status badge element ID.
 * @param {string} dot - Dot color class, or empty for neutral.
 * @param {string} value - Text shown in the badge.
 * @returns {void}
 */
function pill(id, dot, value) {
    const p = $(`#${id}`)
    $(".dot", p).className = `dot ${dot}`
    $("b", p).textContent = value
}

/**
 * Show the WiFi signal strength as bars in the WiFi badge, or remove them when there is none to show.
 * @param {?number} rssi - Signal strength in dBm, or null when the clock is not on a network.
 * @returns {void}
 */
function renderSignal(rssi) {
    const p = $("#pill_wifi")
    $(".signal-bars", p)?.remove()
    if (rssi === null) { p.title = ""; return }
    const level = signalLevel(rssi)
    p.append(signalBars(level))
    p.title = `Connected, ${SIGNAL_WORDS[level - 1].toLowerCase()} signal (${rssi} dBm)`
}

/**
 * Store the latest clock status and refresh connection, source, and glucose badges.
 * Notify dependent controls when the clock first reports LibreLinkUp or Medtronic CareLink as its active source.
 * @param {ClockStatus} s - Latest status response from the clock.
 * @returns {void}
 */
function renderStatus(s) {
    const was = ui.status && ui.status.bgSource
    ui.status = s
    const rssi = s.isConnected && !s.isInAPMode && s.rssi < 0 ? s.rssi : null
    const wifi = s.isInAPMode ? "Setup mode" : rssi !== null ? SIGNAL_WORDS[signalLevel(rssi) - 1] : s.isConnected ? "Connected" : "Not connected"
    pill("pill_wifi", s.isInAPMode ? "warn" : s.isConnected ? "ok" : "bad", wifi)
    renderSignal(rssi)
    pill("pill_internet", s.hasInternet ? "ok" : "bad", s.hasInternet ? "Yes" : "No")
    const st = s.bgSourceStatus
    const text = st === "connected" ? "Connected" : st === "initialized" ? (s.isInAPMode ? "Setup mode" : "Connecting") : `Error: ${SOURCE_STATUS_TEXT[st] || st || "unknown"}`
    pill("pill_source", st === "connected" ? "ok" : st === "initialized" ? "warn" : "bad", text)
    $("#pill_source").title = st ? `Clock status: ${st}` : ""
    const units = form.get("units")
    // LOW and HIGH are words, not values in a unit.
    const reading = readingText(s.sgv, units)
    const shown = reading === "LOW" || reading === "HIGH" ? reading : `${reading} ${unitLabel(units)}`
    pill("pill_reading", s.sgv ? "info" : "", s.sgv ? shown : "–")
    $("#clock_sub").textContent = `${ui.versions.current ? "v" + ui.versions.current + " · " : ""}${location.host} · online`
    if ((s.bgSource === "LIBRELINKUP" || s.bgSource === "MEDTRONIC") && was !== s.bgSource) form.setCtx("status", s.bgSource)
}

/**
 * Replace stale header statuses with Unknown and mark the clock as not answering.
 * @returns {void}
 */
function renderStatusError() {
    ["pill_wifi", "pill_internet", "pill_source", "pill_reading"].forEach(id => pill(id, "", "Unknown"))
    renderSignal(null)
    $("#clock_sub").textContent = `${location.host} · not answering`
}

/**
 * ---------- save ----------
 * Count differences from the saved configuration, update the save bar, and mark tabs containing edits.
 * @returns {void}
 */
function renderDirty() {
    const changes = form.changes()
    const n = changes.length
    $("#dirty_text").textContent = n ? `${n} unsaved change${n > 1 ? "s" : ""} · the clock will restart` : "No unsaved changes"
    $("#discard").hidden = !n
    $$("[data-tab]").forEach(b => {
        const dirty = changes.some(k => tabOfKey(k) === b.dataset.tab)
        const mark = $(".badge-dirty", b)
        if (dirty && !mark) b.append(el("span.badge-dirty", { "aria-label": "has unsaved changes" }))
        if (!dirty && mark) mark.remove()
    })
}

/**
 * Show a blocking progress overlay with a title and message, or hide it when no title is supplied.
 * @param {string | null} title - Heading, or null to dismiss the overlay.
 * @param {string} [text] - Optional progress message.
 * @returns {void}
 */
function overlay(title, text) {
    $("#overlay").hidden = !title
    if (!title) return
    $("#overlay_title").textContent = title
    $("#overlay_text").textContent = text || ""
}

/**
 * Validate the form and focus the first error; otherwise save through the API with progress feedback.
 * Handle setup-network changes, expired login, and reloading settings after a restart.
 * @returns {Promise<void>}
 */
async function save() {
    form.showAllErrors()
    applyErrors()
    const keys = Object.keys(form.errors)
    if (keys.length) {
        const first = keys[0]
        showTab(tabOfKey(first))
        await nextFrame()
        const box = $(`#tab_${tabOfKey(first)} [data-field="${first}"]`)
        if (box) {
            box.scrollIntoView({ block: "center", behavior: "smooth" })
            const control = $("input,select,button", box)
            if (control) control.focus({ preventScroll: true })
        }
        const msg = form.errors[first]
        return toast(keys.length === 1 ? msg : `${keys.length} settings need attention. First: ${msg}`, "bad", 7000)
    }
    const phases = {
        saving: ["Saving", "Sending the settings to the clock…"],
        restarting: ["Restarting", "The clock is restarting to use the new settings."],
    }
    const result = await api.saveSettings(form.saveJson(), {
        setupMode: !!(ui.status && ui.status.isInAPMode),
        onPhase: (phase, seconds) => overlay(phases[phase][0], phases[phase][1] + (seconds ? ` ${seconds} s` : "")),
    })
    if (!result.ok) {
        overlay(null)
        if (result.locked) showLock("Your login expired. Unlock and save again; your changes are still here.")
        return toast(result.error, "bad", 9000)
    }
    if (result.setupMode) {
        form.load(form.saveJson())
        overlay("Saved", `The clock is restarting and will join "${form.get("ssid")}". Connect this phone to that WiFi network. If the clock can't join it, its setup network comes back.`)
        $("#overlay .spinner").hidden = true
        return
    }
    await reloadAfterSave()
    overlay(null)
}

/**
 * Check authentication after restart, then reload the saved settings and rebuild the controls.
 * Show the login screen or a warning if the new configuration cannot be read.
 * @returns {Promise<void>}
 */
async function reloadAfterSave() {
    const auth = await api.authStatus().catch(() => null)
    if (auth && auth.ok && auth.data.enabled && !auth.data.authenticated) {
        form.load(form.saveJson())
        return showLock("Saved. The clock restarted; unlock to continue.")
    }
    const r = await api.loadConfig().catch(() => null)
    if (!(r && r.ok)) return toast("Saved and restarted, but the settings couldn't be read back. Reload the page.", "warn", 8000)
    form.load(r.data)
    ui.patients = null
    // The saved source's controls, such as the CareLink sign-in, follow the status: read it now rather than at the next poll.
    const st = await api.status().catch(() => null)
    if (st && st.ok && st.data) renderStatus(st.data)
    renderAll()
    preview.setConfig(form.saveJson())
    toast("Saved. The clock restarted with the new settings.")
}

/**
 * ---------- login ----------
 * Hide settings and show the password screen with a fresh password field, preserving the draft in memory.
 * @param {string} [message] - Explanation to show above the login form.
 * @returns {void}
 */
function showLock(message) {
    setState("locked")
    for (const id of ["#app", "#savebar", "#loading_screen", "#rename"]) $(id).hidden = true
    editName(false)
    $("#lock_screen").hidden = false
    $("#lock_message").textContent = message || "Settings are locked. Enter the web password to change them."
    $("#lock_password").value = ""
    $("#lock_password").focus()
}

/**
 * Submit the login form without navigation and disable repeat submissions while waiting.
 * On success, reveal the existing draft or load settings for the first time.
 * @param {SubmitEvent} e - Login form submission to intercept.
 * @returns {Promise<void>}
 */
async function unlock(e) {
    e.preventDefault()
    const pw = $("#lock_password").value
    if (!pw) { $("#lock_message").textContent = "Enter the web password."; return }
    $("#lock_submit").disabled = true
    try {
        const r = await api.login(pw)
        if (r.ok && r.data && (r.data.status === "ok" || r.data.status === "disabled")) {
            $("#lock_screen").hidden = true
            $("#lock_btn").hidden = r.data.status !== "ok"
            if (form.loaded) showApp()
            else await loadSettings()
        } else {
            $("#lock_message").textContent = r.status === 401 ? "That password isn't right." : "The clock didn't accept the login."
        }
    } catch (err) {
        $("#lock_message").textContent = err.message
    } finally {
        $("#lock_submit").disabled = false
    }
}

/**
 * End the browser session and reload the page so its normal startup authentication check runs again.
 * @returns {Promise<void>}
 */
async function lock() {
    try { await api.logout() } catch (e) { /* the clock may be restarting */ }
    location.reload()
}

// ---------- start ----------
/**
 * ---------- start ----------
 * Mark the page ready and reveal the settings and save bar while hiding loading and login screens.
 * @returns {void}
 */
function showApp() {
    setState("ready")
    $("#loading_screen").hidden = true
    $("#lock_screen").hidden = true
    $("#app").hidden = false
    $("#savebar").hidden = false
    $("#rename").hidden = false
}

/**
 * Fetch configuration, initialize the form, build the tabs, and restore the selected tab.
 * Once settings are visible, load timezone choices and check firmware versions.
 * @returns {Promise<void>}
 */
async function loadSettings() {
    setState("loading")
    const r = await api.loadConfig().catch(e => ({ ok: false, error: e }))
    if (r.status === 401) return showLock()
    if (!r.ok) {
        $("#loading_text").textContent = r.error ? r.error.message : `The clock answered ${r.status}.`
        $("#loading_retry").hidden = false
        return setState("error")
    }
    form.load(r.data)
    renderAll()
    renderDirty()
    // First setup (no WiFi yet) starts where the WiFi settings are.
    if (!String(r.data.ssid || "").trim()) ui.tab = "system"
    try { const t = sessionStorage.getItem("tab"); if (TABS[t]) ui.tab = t } catch (e) { /* private mode */ }
    showTab(ui.tab)
    showApp()

    // Background loads, one at a time behind the status poll.
    preview.setConfig(form.saveJson())
    preview.start($("#sim_canvas")).catch(e => { $("#sim_note").textContent = e.message })
    loadTimezones()
    loadVersions()
}

/**
 * Load timezone choices and synchronize the selected zone's firmware rule or suggest the browser's zone.
 * If loading fails, retain the current zone for validation and notify the timezone picker.
 * @returns {Promise<void>}
 */
async function loadTimezones() {
    try {
        const list = await api.timezones()
        ui.timezones = list
        ui.timezoneNames = new Set(list.map(z => z.name))
        const zone = Intl.DateTimeFormat().resolvedOptions().timeZone
        const rule = form.get("tz_libc")
        if (!form.get("tz") && rule) {
            // The clock has a time zone rule but no zone name (an older page saved only the rule): name a zone with
            // that rule, this browser's if it has it. Never replace the rule, or a save would move the clock's time.
            const named = list.find(z => z.name === zone && z.value === rule) || list.find(z => z.value === rule)
            if (named) form.set("tz", named.name)
        } else if (!form.get("tz") && ui.timezoneNames.has(zone)) {
            // No zone saved yet: use this browser's (it shows as an unsaved change).
            form.set("tz_libc", list.find(z => z.name === zone).value)
            form.set("tz", zone)
        } else if (ui.timezoneNames.has(form.get("tz"))) {
            // Saving writes the list's rule for the zone, as the zone list may carry a corrected one.
            const libc = list.find(z => z.name === form.get("tz")).value
            if (libc !== form.get("tz_libc")) form.set("tz_libc", libc)
        }
    } catch (e) {
        ui.timezones = []
        ui.timezoneNames = new Set(form.get("tz") ? [form.get("tz")] : [])
    }
    form.setCtx("tzNames", ui.timezoneNames)
}

// The builds nsclock.app publishes. Each manifest names its version and, relative to itself, its files.
const RELEASE_MANIFEST = "https://nsclock.app/manifest.json"
const DEBUG_MANIFEST = "https://nsclock.app/debug/manifest-debug.json"
// Where the firmware goes in flash, which identifies it among a manifest's files.
const FIRMWARE_OFFSET = 0x10000

/**
 * Read a published build's version and firmware address, with a five-second timeout.
 * @param {string} url - The build's manifest.
 * @returns {Promise<{version: string, url: string} | null>} Null when it could not be read.
 */
async function readManifest(url) {
    const ctrl = new AbortController()
    const timer = setTimeout(() => ctrl.abort(), 5000)
    try {
        const res = await fetch(url, { cache: "no-store", signal: ctrl.signal })
        if (!res.ok) return null
        const manifest = await res.json()
        const part = ((manifest.builds || [])[0]?.parts || []).find(p => p.offset === FIRMWARE_OFFSET)
        if (!part || !manifest.version) return null
        return { version: String(manifest.version).replace(/-debug$/, ""), url: new URL(part.path, url).href }
    } catch (e) {
        return null
    } finally {
        clearTimeout(timer)
    }
}

/**
 * Read the clock's version and kind, the builds nsclock.app publishes, and the firmware the clock can
 * go back to, then show what the firmware card offers.
 * @returns {Promise<void>}
 */
async function loadVersions() {
    const v = ui.versions
    v.current = (await api.version().catch(() => "")).trim()
    const status = ui.status || await api.status().then(r => (r.ok ? r.data : null)).catch(() => null)
    v.debug = status && typeof status.debug === "boolean" ? status.debug : null
    const [release, debug] = await Promise.all([readManifest(RELEASE_MANIFEST), readManifest(DEBUG_MANIFEST)])
    v.published = {}
    v.urls = {}
    for (const [kind, build] of [["release", release], ["debug", debug]]) {
        if (!build) continue
        v.published[kind] = build.version
        v.urls[kind] = build.url
    }
    const prev = await api.previousFirmware().catch(() => null)
    v.previous = prev && prev.ok && prev.data && prev.data.available ? prev.data : null
    v.failed = prev && prev.ok && prev.data && prev.data.failed ? prev.data : null
    v.offer = v.debug == null ? { type: "unknown" } : firmwareOffer(v.current, v.debug, v.published)
    renderFirmware()
}

/**
 * Connect navigation, form, authentication, and API events, then check login and load settings.
 * Start status polling after initialization, including on the locked screen.
 * @returns {Promise<void>}
 */
async function start() {
    // On a phone the preview sits above the settings, so a tab tap scrolls to the tab's settings; on a wide
    // screen the preview is beside them and the page goes back to the top.
    const narrow = window.matchMedia("(max-width: 980px)")
    $$("[data-tab]").forEach(b => b.addEventListener("click", () => {
        // Select the clicked tab and bring its first controls into view.
        showTab(b.dataset.tab)
        if (narrow.matches) $("main").scrollIntoView({ block: "start" })
        else window.scrollTo({ top: 0 })
    }))
    // A phone opens with the preview's reading controls folded, so the settings start near the top.
    if (narrow.matches) $(".sim-controls").open = false
    // Arrow keys move between the top tabs.
    $(".tabs").addEventListener("keydown", e => {
        const tabs = $$(".tabs [role=tab]")
        const i = tabs.indexOf(document.activeElement)
        if (i < 0) return
        const next = { ArrowRight: (i + 1) % tabs.length, ArrowLeft: (i - 1 + tabs.length) % tabs.length, Home: 0, End: tabs.length - 1 }[e.key]
        if (next == null) return
        e.preventDefault()
        tabs[next].focus()
        showTab(tabs[next].dataset.tab)
    })
    const lockInput = $("#lock_password")
    lockInput.parentNode.insertBefore(passwordGroup(lockInput), null)
    $$("[data-icon]").forEach(n => n.prepend(icon(n.dataset.icon)))
    wireName()
    wirePreview(form)
    $("#save").addEventListener("click", save)
    $("#discard").addEventListener("click", () => { form.discard(); renderAll(); preview.setConfig(form.saveJson()) })
    $("#lock_form").addEventListener("submit", unlock)
    $("#lock_btn").addEventListener("click", lock)
    $("#loading_retry").addEventListener("click", () => location.reload())

    form.on("change", key => {
        renderDirty()
        if (!key.startsWith("ctx.")) preview.setConfig(form.saveJson())
    })
    form.on("load", renderDirty)
    form.on("load", () => { ui.fileReport = null })
    form.on("load", () => { renderName(); editName(false) })
    form.on("errors", () => applyErrors())
    api.on("status", renderStatus)
    api.on("status-error", renderStatusError)
    api.on("locked", () => { if (document.body.dataset.state === "ready") showLock("Your login expired. Unlock to continue; your changes are still here.") })
    // Ask the browser to warn before navigation if leaving would discard unsaved edits.
    window.addEventListener("beforeunload", e => { if (form.loaded && form.changes().length && document.body.dataset.state === "ready") { e.preventDefault(); e.returnValue = "" } })

    // Status can take seconds while the clock checks the internet, so it starts after the settings. It needs
    // no login, so the badges work on the lock screen too.
    const auth = await api.authStatus().catch(() => null)
    if (auth && auth.ok && auth.data) {
        $("#lock_btn").hidden = !(auth.data.enabled && auth.data.authenticated)
        if (auth.data.enabled && !auth.data.authenticated) {
            showLock()
            return api.startStatus()
        }
    }
    await loadSettings()
    api.startStatus()
}

// For the site tests and for poking at the page from the console.
window.nsclock = { form, api, preview, ui }

start()
