// Build settings tabs and reusable controls from the form's editable draft.
// Controls write through form.set(); subscriptions rebuild dependent controls and display validation errors.

/**
 * Browser hints and edit behavior for a text or password control.
 * @typedef {Object} TextInputOptions
 * @property {string} [type='text'] HTML input type, such as text, email, or password.
 * @property {string} [placeholder] Hint displayed while the control is empty.
 * @property {number} [maxlength] Maximum number of input characters.
 * @property {string} [autocomplete='off'] Browser autocomplete hint.
 * @property {boolean} [trim=false] Trim surrounding whitespace when the change is committed.
 */

/**
 * Turn a settings key into the stable DOM ID used by input controls and their labels.
 * @param {string} key - Settings key to turn into an input ID.
 * @returns {string}
 */
const idFor = key => "f_" + key

/**
 * ---------- building blocks ----------
 * Wrap a control with its label, optional help, and an error message slot keyed to form validation.
 * @param {string} key - Validation key for this field.
 * @param {string | null} label - Label text, or null to omit it.
 * @param {HTMLElement} control - Input element or a container of controls.
 * @param {string} [help] - Optional explanation below the control.
 * @returns {HTMLElement}
 */
function field(key, label, control, help) {
    const target = control.matches("input,select") ? control : control.querySelector("input,select")
    return el("div.field", { dataset: { field: key } },
        label ? el("label", { for: target ? target.id : null }, label) : null,
        control,
        help ? el("p.help", help) : null,
        el("p.err", { hidden: true }))
}

/**
 * Build a dropdown from option/value pairs and the current draft value.
 * On selection, write back a string or number and mark the field as touched for validation.
 * @param {string} key - Draft setting to bind.
 * @param {SelectOption[]} options - Available values and labels.
 * @param {{numeric?: boolean}} [settings={}] - Whether selected values are stored as numbers.
 * @returns {HTMLSelectElement}
 */
function selectInput(key, options, { numeric = false } = {}) {
    const current = form.get(key)
    const s = el("select", { id: idFor(key), name: key })
    if (!options.some(([v]) => String(v) === String(current == null ? "" : current))) s.add(new Option("Choose…", ""))
    for (const [v, label] of options) s.add(new Option(label, v))
    s.value = current == null ? "" : String(current)
    // Save the selected option using the requested value type and reveal any validation error.
    s.addEventListener("change", () => {
        form.set(key, numeric && s.value !== "" ? Number(s.value) : s.value)
        form.touch(key)
    })
    return s
}

/**
 * Create a draft-bound text input with optional trimming and password visibility controls.
 * Update on typing and mark the field as touched when its change is committed.
 * @param {string} key - Draft setting to bind.
 * @param {TextInputOptions} [options={}] - Input type, browser hints, and trimming behavior.
 * @returns {HTMLElement}
 */
function textInput(key, { type = "text", placeholder, maxlength, autocomplete = "off", trim = false } = {}) {
    const input = el("input", { id: idFor(key), name: key, type, placeholder, maxlength, autocomplete, spellcheck: "false", autocapitalize: "off" })
    input.value = form.get(key) == null ? "" : String(form.get(key))
    input.addEventListener("input", () => form.set(key, input.value))
    // Trim committed text when requested and mark the field as ready to show errors.
    input.addEventListener("change", () => {
        if (trim && input.value !== input.value.trim()) { input.value = input.value.trim(); form.set(key, input.value) }
        form.touch(key)
    })
    return type === "password" ? passwordGroup(input) : input
}

/**
 * Wrap a password input with a button that switches between masked and visible text.
 * @param {HTMLInputElement} input - Password input to wrap with a visibility button.
 * @returns {HTMLElement}
 */
function passwordGroup(input) {
    const btn = el("button.btn.icon", { type: "button", "aria-label": "Show password" }, icon("eye"))
    // Toggle password masking and update the icon and accessible button label together.
    btn.addEventListener("click", () => {
        const show = input.type === "password"
        input.type = show ? "text" : "password"
        btn.replaceChildren(icon(show ? "eyeOff" : "eye"))
        btn.setAttribute("aria-label", show ? "Hide password" : "Show password")
    })
    return el("div.input-group", input, btn)
}

/**
 * Display glucose in the selected units or a plain integer, converting edits back into the draft.
 * Keep invalid text intact so validation can explain it instead of silently changing it.
 * @param {string} key - Draft setting to bind.
 * @param {{units?: GlucoseUnits}} [options={}] - Glucose units; omit for a plain integer input.
 * @returns {HTMLElement}
 */
function numberInput(key, { units } = {}) {
    const glucose = units !== undefined
    const input = el("input", { id: idFor(key), name: key, type: "text", inputmode: units === "mmol" ? "decimal" : "numeric", autocomplete: "off" })
    input.value = glucose ? mgdlToText(form.get(key), units) : form.get(key) == null ? "" : String(form.get(key))
    // Convert typed text into the stored numeric units, preserving invalid input for validation.
    input.addEventListener("input", () => {
        const v = glucose ? textToMgdl(input.value, units) : /^\d+$/.test(input.value.trim()) ? parseInt(input.value, 10) : NaN
        form.set(key, Number.isNaN(v) ? input.value : v)
    })
    input.addEventListener("change", () => form.touch(key))
    return glucose ? el("div.unit", input, el("span", unitLabel(units))) : input
}

/**
 * Build a labelled on/off switch initialized from the draft and write its boolean value on change.
 * @param {string} key - Boolean setting to bind.
 * @param {string} title - Switch label.
 * @param {string | null} desc - Optional explanatory text.
 * @returns {HTMLElement}
 */
function toggleRow(key, title, desc) {
    const input = el("input", { type: "checkbox", id: idFor(key), name: key, role: "switch" })
    input.checked = !!form.get(key)
    input.addEventListener("change", () => form.set(key, input.checked))
    return el("div.switch-row", { dataset: { field: key } },
        el("div.text", el("label", { for: input.id }, el("h3", title)), desc ? el("p.help", desc) : null),
        el("label.switch", input, el("span")))
}

/**
 * Build a row of mutually exclusive option buttons and save the selected value to the draft.
 * Use aria-pressed to show the current choice and mark changes for validation.
 * @param {string} key - Draft setting to bind.
 * @param {SelectOption[]} options - Button values and labels.
 * @param {{numeric?: boolean, label?: string, prop?: string}} [settings={}] - Value conversion and accessible group label.
 * @returns {HTMLElement}
 */
function segmented(key, options, { numeric = false, label, prop } = {}) {
    const name = prop ? `${key}_${prop}` : key
    const get = () => (prop ? (form.get(key) || {})[prop] : form.get(key))
    const put = v => form.set(key, prop ? { ...form.get(key), [prop]: v } : v)
    const box = el("div.seg", { role: "group", "aria-label": label, id: idFor(name) })
    const paint = () => $$("button", box).forEach(b => b.setAttribute("aria-pressed", String(String(get()) === b.dataset.value)))
    for (const [value, text] of options) {
        box.append(el("button", {
            type: "button", dataset: { value: String(value) },
            onclick: () => { put(numeric ? Number(value) : String(value)); form.touch(name); paint() },
        }, text))
    }
    paint()
    return box
}

/**
 * Build a color picker as labelled swatches, for palettes too long to read as a row of text buttons.
 * @param {string} key - Draft setting to bind.
 * @param {SelectOption[]} options - Color names and labels.
 * @param {{prop?: string, label?: string, fallback?: string}} [settings={}] - Nested property, accessible group label, and the color shown while the setting is unset.
 * @returns {HTMLElement}
 */
function swatches(key, options, { prop, label, fallback } = {}) {
    const name = prop ? `${key}_${prop}` : key
    const get = () => (prop ? (form.get(key) || {})[prop] : form.get(key)) || fallback
    const put = v => form.set(key, prop ? { ...form.get(key), [prop]: v } : v)
    const box = el("div.swatches", { role: "group", "aria-label": label, id: idFor(name) })
    /**
     * Mark the swatch matching the draft as selected.
     * @returns {void}
     */
    const paint = () => $$("button", box).forEach(b => b.setAttribute("aria-pressed", String(b.dataset.value === get())))
    for (const [value, text] of options) {
        box.append(el("button.swatch", { type: "button", dataset: { value }, onclick: () => { put(value); form.touch(name); paint() } },
            el("i", { style: `background:${COLOR_HEX[value]}` }), text))
    }
    paint()
    return box
}

/**
 * Subscribe a DOM block to form changes and unsubscribe on the next change after it leaves the page.
 * @param {Node} node - Element whose attachment controls the subscription lifetime.
 * @param {(key: string) => void} fn - Callback for a changed setting or context key.
 * @returns {void}
 */
function onChangeWhileAttached(node, fn) {
    const off = form.on("change", key => (node.isConnected ? fn(key) : off()))
}

/**
 * Rebuild a DOM block when one of its dependency keys changes, restoring focus and visible errors.
 * Use this for structural changes, not typing dependencies that would replace an active text input.
 * @param {string[]} deps - Setting/context keys that trigger rebuilding.
 * @param {() => Node} build - Callback that creates the replacement block.
 * @returns {HTMLElement}
 */
function reactive(deps, build) {
    const box = el("div.stack")
    /**
     * Replace the block with newly built controls, then apply any validation messages to them.
     * @returns {void}
     */
    const draw = () => {
        box.replaceChildren(build())
        applyErrors(box)
    }
    draw()
    // Rebuild only for relevant changes and restore focus to a replacement control with the same ID.
    onChangeWhileAttached(box, key => {
        if (!deps.includes(key)) return
        const active = document.activeElement && document.activeElement.id
        draw()
        const again = active && document.getElementById(active)
        if (again && box.contains(again)) again.focus({ preventScroll: true })
    })
    return box
}

/**
 * Build a settings section with a heading, optional subtitle/action, and supplied content.
 * @param {string} title - Section heading.
 * @param {string | null} subtitle - Optional subtitle.
 * @param {HTMLElement} body - Controls to place in the card.
 * @param {{aside?: Node, id?: string}} [options={}] - Optional heading action and element ID.
 * @returns {HTMLElement}
 */
function card(title, subtitle, body, { aside, id } = {}) {
    return el("section.card", { id },
        el("div.card-head", el("div", el("h2", title), subtitle ? el("p", subtitle) : null), aside || null),
        body)
}

/**
 * Match visible form errors to data-field containers, updating messages, styling, and aria-invalid.
 * @param {ParentNode} [root=document] - Container whose field errors should be refreshed.
 * @returns {void}
 */
function applyErrors(root = document) {
    const errors = form.visibleErrors()
    $$("[data-field]", root).forEach(box => {
        const msg = errors[box.dataset.field]
        box.classList.toggle("invalid", !!msg)
        const p = $(":scope > .err", box)
        if (p) { p.hidden = !msg; p.textContent = msg || "" }
        const control = $("input,select", box)
        if (control) control.setAttribute("aria-invalid", msg ? "true" : "false")
    })
}

/**
 * Show a temporary status notice and replace any existing dismissal timer so the latest message stays visible.
 * @param {string} message - Status text to display.
 * @param {string} [kind="ok"] - Notice style such as ok, warn, or bad.
 * @param {number} [ms=4500] - Time before hiding the notice, in milliseconds.
 * @returns {void}
 */
function toast(message, kind = "ok", ms = 4500) {
    const t = $("#toast")
    t.replaceChildren(el(`div.notice.${kind}`, message))
    t.hidden = false
    clearTimeout(t._timer)
    t._timer = setTimeout(() => { t.hidden = true }, ms)
}

/**
 * ---------- Display ----------
 * Assemble the Display tab from face, schedule, brightness, stale-data, and time cards.
 * @returns {HTMLElement}
 */
function displayTab() {
    return el("div.panel-stack", facesCard(), faceSwitchCard(), faceScheduleCard(), surpriseModeCard(), brightnessCard(), oldDataCard(), timeCard())
}

/**
 * Build the manual face-switch card: show any face immediately without
 * touching the clock, for displays mounted out of reach. Temporary, like the
 * side buttons: it does not change the default face, schedule, or cycling.
 * @returns {HTMLElement}
 */
function faceSwitchCard() {
    const select = el("select", { id: "face_switch_select", "aria-label": "Face to show" })
    select.add(new Option("Select…", ""))
    for (const f of FACES) select.add(new Option(f.name, f.id))
    const currentFace = el("span.live-value", "…")
    const nowShowing = el("p.help", "Now showing: ", currentFace)
    const setNowShowing = id => {
        const f = FACES.find(x => x.id === id)
        currentFace.textContent = f ? f.name : "…"
    }
    const status = el("p.help")
    const btn = el("button.btn", { type: "button", disabled: true }, "Switch now")
    select.addEventListener("change", () => { btn.disabled = !select.value })
    btn.addEventListener("click", async () => {
        const id = select.value
        btn.disabled = true
        status.textContent = "Switching…"
        try {
            const r = await api.switchFace(id)
            if (!r.ok || !r.data || r.data.status !== "ok") throw new Error(r.data && r.data.error)
            select.value = ""
            setNowShowing(id)
            status.textContent = ""
        } catch (e) {
            status.textContent = "Can't show the selected face."
        } finally {
            btn.disabled = !select.value
        }
    })
    const node = card("Switch face now",
        "Show a face immediately without touching the clock — handy when it is mounted out of reach. This is temporary, like the side buttons: it does not change the default face, schedule, or cycling settings.",
        el("div.stack", nowShowing, el("div.row", select, btn), status),
        { id: "card_faceswitch" })
    // Offer the card only while the clock has recent glucose values to show.
    const applyStatus = s => {
        node.hidden = !(s && !s.isInAPMode && s.hasRecentData)
        if (s && typeof s.faceId === "string") setNowShowing(s.faceId)
    }
    // Rebuilding the tab replaces this card, so each listener removes itself once its card is gone.
    const whileAttached = (event, fn) => {
        const off = api.on(event, arg => (node.isConnected ? fn(arg) : off()))
    }
    whileAttached("status", applyStatus)
    whileAttached("status-error", () => { node.hidden = true })
    applyStatus(ui.status)
    return node
}

/**
 * Build active-face selection, default-face, and cycling controls.
 * Disable cycling while daily scheduling is enabled and show the interval only while cycling.
 * @returns {HTMLElement}
 */
function facesCard() {
    // Rebuild the lists when the default, cycling switch, or active faces change.
    const faces = reactive(["default_face", "face_cycle_enabled", "inactive_faces"], () => {
        const cycling = !!form.get("face_cycle_enabled")
        const inactive = form.get("inactive_faces") || []
        const active = activeFaceIds(inactive)
        const thumbs = []
        const more = FACES.filter(x => !active.includes(x.id))
        // focusId names the control to focus once the lists are rebuilt, since the tapped button is replaced.
        const setInactive = (next, focusId) => {
            // Kept in the order of FACES, so the saved list does not depend on the order of taps.
            next = FACES.map(f => f.id).filter(id => next.includes(id))
            const nowActive = activeFaceIds(next)
            // The default face is one of the active ones, so it moves before the list it is picked from.
            if (nowActive.length && !nowActive.includes(form.get("default_face"))) form.set("default_face", nowActive[0])
            form.set("inactive_faces", next)
            form.touch("inactive_faces")
            const target = document.getElementById(focusId)
            if (target) target.focus()
        }
        // After a Remove, focus moves to the face now in its place in the list, or the one before it.
        const removeFocus = i => {
            const rest = active.filter((_, j) => j !== i)
            const id = rest[Math.min(i, rest.length - 1)]
            return rest.length > 1 ? "face_remove_" + id : "face_show_" + id
        }
        // After an Add, focus moves to the next face in the gallery, or to the added face once the gallery is empty.
        const addFocus = (i, added) => {
            const rest = more.filter((_, j) => j !== i)
            return rest.length ? "face_add_" + rest[Math.min(i, rest.length - 1)].id : "face_remove_" + added
        }
        // A face the clock's firmware doesn't draw keeps its place, without a picture.
        const thumb = id => {
            const canvas = el("canvas", { width: 192, height: 48, "aria-hidden": "true", hidden: preview.faceCount > 0 && !preview.hasFace(id) })
            thumbs.push({ canvas, face: id })
            return canvas
        }

        const activeList = el("ul.face-list", { "aria-label": "Active clock faces" })
        FACES.filter(x => active.includes(x.id)).forEach((f, i) => {
            const isDefault = !cycling && form.get("default_face") === f.id
            activeList.append(el("li.face-row", { dataset: { face: f.id } },
                el("button.face-show", { id: "face_show_" + f.id, type: "button", "aria-label": `Show ${f.name} in the preview`, onclick: () => preview.showFace(f.id) },
                    thumb(f.id),
                    el("span.face-text", el("span.face-title", f.name, isDefault ? el("span.tag", "Default") : null), el("span.help", f.about))),
                el("button.btn.sm", {
                    id: "face_remove_" + f.id, type: "button", "aria-label": `Remove ${f.name}`, disabled: active.length <= 1,
                    title: active.length <= 1 ? "At least one face stays active" : null,
                    onclick: () => setInactive([...inactive, f.id], removeFocus(i)),
                }, "Remove")))
        })

        const gallery = el("div.faces", { role: "group", "aria-label": "More clock faces" })
        more.forEach((f, i) => {
            gallery.append(el("div.face", { dataset: { face: f.id } },
                el("button.face-show", { id: "face_show_" + f.id, type: "button", "aria-label": `Show ${f.name} in the preview`, onclick: () => preview.showFace(f.id) },
                    thumb(f.id), el("span.face-title", f.name), el("span.help", f.about)),
                el("button.btn.sm", {
                    id: "face_add_" + f.id, type: "button", "aria-label": `Add ${f.name}`,
                    onclick: () => { preview.showFace(f.id); setInactive(inactive.filter(x => x !== f.id), addFocus(i, f.id)) },
                }, "Add")))
        })
        preview.setThumbs(thumbs)
        return el("div.field.stack", { dataset: { field: "inactive_faces" } },
            el("p.help", "The faces you use. The left and right buttons move only between these, and cycling runs through them in this order. Tap a face to see it in the preview."),
            activeList, el("p.err", { hidden: true }),
            more.length ? drawer(`More faces (${more.length})`, el("div.stack",
                el("p.help", "Tap a face to see it in the preview, and Add to use it."), gallery), "more_faces") : null)
    })
    const defaultFace = reactive(["face_cycle_enabled", "inactive_faces"], () => {
        if (form.get("face_cycle_enabled")) return el("span", { hidden: true })
        const active = FACES.filter(f => activeFaceIds(form.get("inactive_faces")).includes(f.id))
        return field("default_face", "Face shown by default", selectInput("default_face", active.map(f => [f.id, f.name])))
    })
    // Show the cycling interval buttons only when automatic face cycling is enabled.
    const interval = reactive(["face_cycle_enabled"], () => form.get("face_cycle_enabled")
        ? field("face_cycle_interval_seconds", "Change face every", segmented("face_cycle_interval_seconds", CYCLE_INTERVALS, { numeric: true, label: "Change face every" }))
        : el("span", { hidden: true }))
    // Rebuild the cycling switch when scheduling changes so the two modes cannot be enabled together.
    const cyclingToggle = reactive(["face_schedule_enabled"], () => {
        const row = toggleRow("face_cycle_enabled", "Cycle through the active faces automatically",
            "Cycling needs at least two active faces. Turn off the daily schedule to enable cycling.")
        $("input", row).disabled = !!form.get("face_schedule_enabled")
        return row
    })
    // How many of the faces are active, kept current as faces are added and removed.
    const activeCount = () => `${activeFaceIds(form.get("inactive_faces")).length} of ${FACES.length} active`
    const countTag = el("span.tag", activeCount())
    onChangeWhileAttached(countTag, key => { if (key === "inactive_faces") countTag.textContent = activeCount() })
    return card("Clock faces", "Pictures are drawn by the clock's own firmware code, with the settings on this page.", el("div.stack", faces, defaultFace, faceDrawers(), deviceFacesNote(), el("hr.divider"),
        cyclingToggle, interval), { aside: countTag, id: "card_faces" })
}

// Settings that belong to a face, by face id, shown in a drawer while that face is active. Faces sharing
// settings share one drawer, titled with the active faces it covers.
const FACE_DRAWERS = { big_text: bigTextSettings, unicorn: unicornSettings, simple_dark: darkFaceSettings, race_car: raceCarSettings, dragon: dragonSettings, big_text_dark: darkFaceSettings }

function faceDrawers() {
    return reactive(["inactive_faces"], () => {
        const active = activeFaceIds(form.get("inactive_faces"))
        const faces = FACES.filter(f => FACE_DRAWERS[f.id] && active.includes(f.id))
        if (!faces.length) return el("span", { hidden: true })
        const builds = [...new Set(faces.map(f => FACE_DRAWERS[f.id]))]
        return el("div.stack", el("hr.divider"), ...builds.map(build =>
            drawer(faces.filter(f => FACE_DRAWERS[f.id] === build).map(f => f.name).join(" and "), build())))
    })
}

// What the sensor, pump, and IoB and CoB faces need from Nightscout, shown while one of them is active.
function deviceFacesNote() {
    return reactive(["inactive_faces"], () => {
        const active = activeFaceIds(form.get("inactive_faces"))
        if (!DEVICE_FACES.some(id => active.includes(id))) return el("span", { hidden: true })
        return el("p.help", "The sensor, pump, and IoB and CoB faces need Nightscout as the data source. Add their plugins to the ENABLE "
            + "setting of your Nightscout site: sage for the sensor, cage or iage and pump for the pump, iob and cob. Ages and batteries "
            + "change color at the limits set in Nightscout. Its sensor limits fit a 7-day sensor unless you change SAGE_WARN and SAGE_URGENT.")
    })
}

// Open the drawer when a setting needs attention.
// key keeps a drawer open across rebuilds when its title changes (a count, say); it defaults to the title.
function drawer(title, body, key = title) {
    const panel = el("div.stack", { hidden: !ui.openDrawers.has(key) }, body)
    const toggle = el("button.btn.sm", { type: "button" })
    const setOpen = open => {
        panel.hidden = !open
        toggle.textContent = open ? "Hide" : "Show"
        toggle.setAttribute("aria-expanded", String(open))
        open ? ui.openDrawers.add(key) : ui.openDrawers.delete(key)
    }
    toggle.addEventListener("click", () => setOpen(panel.hidden))
    setOpen(!panel.hidden)
    const off = form.on("errors", () => {
        if (!panel.isConnected) return off()
        if (panel.hidden && $(".invalid", panel)) setOpen(true)
    })
    return el("div.drawer", el("div.row.spread", el("h3", title), toggle), panel)
}

function bigTextSettings() {
    return el("div.stack",
        field("face_big_text_early_stale_color", "Color when a reading is late", segmented("face_big_text", EARLY_STALE_COLORS, { prop: "early_stale_color", label: "Color when a reading is late" }),
            "Color late readings until the old-data threshold. Urgent readings keep their glucose color. Off keeps the usual glucose colors."),
        field("face_big_text_early_stale_minutes", "Late after", segmented("face_big_text", EARLY_STALE_MINUTES, { numeric: true, prop: "early_stale_minutes", label: "Late after" })),
        field("face_big_text_age_dots", "Age dots", segmented("face_big_text", AGE_DOTS, { prop: "age_dots", label: "Age dots" }),
            "One dot under the trend arrow for each minute since the last reading, up to five."))
}

function unicornSettings() {
    return reactive(["face_unicorn"], () => {
        const moving = (form.get("face_unicorn") || {}).mane === "moving"
        return el("div.stack",
            field("face_unicorn_mane", "Mane", segmented("face_unicorn", MANE_MODES, { prop: "mane", label: "Mane" }),
                "A moving mane moves its colors while the reading is fresh, and stops in the old data color when data is old."),
            moving ? field("face_unicorn_speed", "Speed", segmented("face_unicorn", ANIMATION_SPEEDS, { prop: "speed", label: "Speed" })) : null,
            moving ? field("face_unicorn_flow", "Motion", segmented("face_unicorn", MANE_FLOWS, { prop: "flow", label: "Motion" }),
                "Top to bottom rolls the colors down the bands. Colors scroll back slides them from the head toward the tips. Light runs along the bands keeps each band's color and runs a light toward the tips.") : null)
    })
}

function dragonSettings() {
    return el("div.stack",
        field("face_dragon_speed", "Speed", segmented("face_dragon", ANIMATION_SPEEDS, { prop: "speed", label: "Speed" }),
            "The flame moves while the reading is fresh, and goes out when data is old."))
}

function raceCarSettings() {
    return el("div.stack",
        field("face_race_car_speed", "Speed", segmented("face_race_car", ANIMATION_SPEEDS, { prop: "speed", label: "Speed" }),
            "The speed lines show the glucose color while the reading is fresh, and the race stops in the old data color when data is old."))
}

function darkFaceSettings() {
    const valueColor = field("face_simple_dark_value_color", "Number color",
        swatches("face_simple_dark", DARK_VALUE_COLORS, { prop: "value_color", label: "Number color", fallback: "white" }),
        "Both dark faces use it. Urgent readings and the trend arrow keep the glucose colors, and old data uses the old data color.")
    // Only Big text (dark) has room for age dots under its arrow.
    if (!activeFaceIds(form.get("inactive_faces")).includes("big_text_dark")) return valueColor
    return el("div.stack", valueColor,
        field("face_big_text_dark_age_dots", "Age dots on Big text (dark)", segmented("face_big_text_dark", AGE_DOTS, { prop: "age_dots", label: "Age dots on Big text (dark)" }),
            "One dot under the trend arrow for each minute since the last reading, up to five."))
}

/**
 * Build editable daily time/face/brightness rows backed by the schedule array in the form.
 * Keep scheduling exclusive with cycling and limit additions to eight rows.
 * @returns {HTMLElement}
 */
function faceScheduleCard() {
    const key = "face_schedule"
    // Disable the schedule switch while automatic cycling is enabled.
    const toggle = reactive(["face_cycle_enabled"], () => {
        const row = toggleRow("face_schedule_enabled", "Change face and brightness on a daily schedule",
            "Turn off face cycling to enable the schedule. Times use the clock's time zone and repeat every day.")
        $("input", row).disabled = !!form.get("face_cycle_enabled")
        return row
    })
    // Create the row editor when scheduling is enabled and hide it otherwise.
    const body = reactive(["face_schedule_enabled", "inactive_faces"], () => {
        if (!form.get("face_schedule_enabled")) return el("span", { hidden: true })
        const rows = el("div.stack")
        /**
         * Copy the schedule array before changing rows so form.set can detect the edit.
         * @returns {FaceScheduleEntry[]}
         */
        const list = () => clone(form.get(key))
        const brightnessOptions = [[100, "Auto: balanced"], [101, "Auto: for darker rooms"], [102, "Red: for dark bedrooms"],
            ...Array.from({ length: 10 }, (_, i) => [i + 1, `Manual: ${i + 1}`])]
        /**
         * Rebuild schedule rows from the draft and disable Add time at the eight-row limit.
         * @returns {void}
         */
        const draw = () => {
            rows.replaceChildren(...list().map((entry, i) => {
                /**
                 * Merge an edit into this schedule row, save the copied array, and expose validation errors.
                 * @param {Partial<FaceScheduleEntry>} patch - Row properties to replace in the copied array.
                 * @returns {void}
                 */
                const update = patch => {
                    const next = list()
                    next[i] = { ...next[i], ...patch }
                    form.set(key, next)
                    form.touch(key)
                }
                const time = el("input", { id: `schedule_${i}_time`, type: "time", step: 60 })
                time.value = entry.time
                time.addEventListener("input", () => update({ time: time.value }))
                /**
                 * Build a row-specific dropdown whose changes store a string face ID or numeric brightness.
                 * @param {'face' | 'brightness'} name - Schedule entry property to edit.
                 * @param {SelectOption[]} options - Available values and labels.
                 * @returns {HTMLSelectElement}
                 */
                const select = (name, options) => {
                    const control = el("select", { id: `schedule_${i}_${name}` })
                    for (const [value, label] of options) control.add(new Option(label, value))
                    control.value = String(entry[name])
                    control.addEventListener("change", () => update({ [name]: name === "brightness" ? Number(control.value) : control.value }))
                    return control
                }
                return el("div.stack",
                    el("div.grid",
                        field(key + "_time", "Time", time),
                        field(key + "_face", "Clock face", select("face", FACES.filter(f => activeFaceIds(form.get("inactive_faces")).includes(f.id)).map(f => [f.id, f.name]))),
                        field(key + "_brightness", "Brightness", select("brightness", brightnessOptions))),
                    // Remove the chosen row from a copied array, validate it, and rebuild row indices and controls.
                    el("button.btn.sm", { type: "button", "aria-label": `Remove scheduled time ${i + 1}`, onclick: () => {
                        const next = list()
                        next.splice(i, 1)
                        form.set(key, next)
                        form.touch(key)
                        draw()
                    } }, icon("trash"), "Remove time"))
            }))
            add.disabled = list().length >= 8
        }
        // Append a default schedule row, validate the array, and redraw the editor.
        const add = el("button.btn.sm", { type: "button", onclick: () => {
            form.set(key, [...list(), { time: "22:00", face: activeFaceIds(form.get("inactive_faces"))[0], brightness: 100 }])
            form.touch(key)
            draw()
        } }, icon("plus"), "Add time")
        draw()
        return field(key, null, el("div.stack", rows, add),
            "Add up to 8 different times. Each row applies its face and brightness until the next scheduled time, including overnight.")
    })
    return card("Daily schedule", null, el("div.stack", toggle, body), { id: "card_schedule" })
}

/** Surprise mode toggle: when on and BG is shown as exactly 100 or 5.6, the Nyan unicorn
 * runs across the screen, then the selected face returns. */
function surpriseModeCard() {
    const toggle = toggleRow("surprise_mode", "100/5.6 surprise mode",
        "When BG shows exactly 100 mg/dl or 5.6 mmol/l, the Nyan unicorn runs across the screen, then the selected face returns.")
    return card("100/5.6 surprise mode", null, el("div.stack", toggle), { id: "card_surprise" })
}

/**
 * Build automatic and red brightness choices and a manual slider, remembering the last manual level within the card.
 * @returns {HTMLElement}
 */
function brightnessCard() {
    let lastManual = form.get("brightness_level") >= 1 && form.get("brightness_level") <= 10 ? form.get("brightness_level") : 5
    // Rebuild the mode choices and optional manual slider whenever the stored brightness level changes.
    const body = reactive(["brightness_level"], () => {
        const level = form.get("brightness_level")
        const mode = brightnessMode(level)
        const seg = el("div.seg", { role: "group", "aria-label": "Brightness", id: idFor("brightness_level") },
            ...BRIGHTNESS_MODES.map(([m, text, value]) => el("button", {
                type: "button", "aria-pressed": String(mode === m), dataset: { value: m },
                onclick: () => form.set("brightness_level", value == null ? lastManual : value),
            }, text)))
        if (mode === "red") return el("div.stack", field("brightness_level", null, seg,
            "The lowest brightness with only the red LEDs lit, for a dark bedroom. Every reading shows in red, so the glucose range colors are not shown."))
        if (mode !== "manual") return el("div.stack", field("brightness_level", null, seg, "Follows the clock's light sensor. Try the room light slider in the preview."))
        const range = el("input", { type: "range", min: 1, max: 10, step: 1, id: "f_brightness_manual", "aria-label": "Manual brightness" })
        range.value = String(level)
        const out = el("output", String(level))
        // Remember and save the slider level as a number so switching back to manual restores it.
        range.addEventListener("input", () => {
            out.textContent = range.value
            lastManual = Number(range.value)
            form.set("brightness_level", lastManual)
        })
        return el("div.stack", field("brightness_level", null, seg),
            el("div.range-row", el("label.label", { for: range.id }, "Level"), range, out),
            el("p.help", "1 is the dimmest. Long-pressing the clock's left or right button also changes it."))
    })
    return card("Brightness level", null, body, { id: "card_brightness" })
}

/**
 * Build stale-data color choices and conditionally show the custom no-data timer input.
 * @returns {HTMLElement}
 */
function oldDataCard() {
    return card("When data is old", null, el("div.stack",
        field("data_old_color", "Color", swatches("data_old_color", OLD_DATA_COLORS, { label: "Color when data is old", fallback: "gray" }),
            "Also used for the \"no data\" screen. Gray is not visible at the lowest brightness, so if you run the clock dim, choose one of the others to keep stale readings readable."),
        el("hr.divider"),
        toggleRow("custom_nodatatimer_enable", "Show data as old after", "Minutes without a reading before the clock shows data as old. Otherwise 20 minutes."),
        reactive(["custom_nodatatimer_enable"], () => form.get("custom_nodatatimer_enable")
            ? el("div.grid", field("custom_nodatatimer", "Minutes (6 to 60)", numberInput("custom_nodatatimer")))
            : el("span", { hidden: true }))),
        { id: "card_old_data" })
}

/**
 * Build timezone and time-format controls, storing both the selected zone name and its firmware rule.
 * @returns {HTMLElement}
 */
function timeCard() {
    const tz = reactive(["ctx.tzNames", "tz"], () => {
        const list = ui.timezones
        if (!list) return field("tz", "Clock time zone", el("select", { id: idFor("tz"), disabled: true }, el("option", form.get("tz") || "Loading time zones…")))
        const s = el("select", { id: idFor("tz"), name: "tz" })
        s.add(new Option("Choose…", ""))
        for (const z of list) s.add(new Option(z.name, z.name))
        s.value = ui.timezoneNames.has(form.get("tz")) ? form.get("tz") : ""
        // Save both the selected timezone name and its matching libc rule, then mark it for validation.
        s.addEventListener("change", () => {
            const z = list.find(x => x.name === s.value)
            form.set("tz_libc", z ? z.value : "")
            form.set("tz", z ? z.name : "")
            form.touch("tz")
        })
        // One tap to put the clock in the zone this phone or computer is in.
        const browserZone = Intl.DateTimeFormat().resolvedOptions().timeZone
        const suggest = ui.timezoneNames.has(browserZone) && form.get("tz") !== browserZone
            ? el("button.btn.sm", { type: "button", id: "use_browser_tz", onclick: () => { s.value = browserZone; s.dispatchEvent(new Event("change")) } }, `Use ${browserZone}`)
            : null
        return field("tz", "Clock time zone", suggest ? el("div.row", s, suggest) : s, list.length ? null : "The time zone list could not be loaded.")
    })
    return card("Time", null, el("div.grid", tz,
        field("time_format", "Time format", segmented("time_format", TIME_FORMATS, { label: "Time format" }))), { id: "card_time" })
}

/**
 * ---------- Glucose ----------
 * Assemble the Glucose tab from data-source controls and glucose range settings.
 * @returns {HTMLElement}
 */
function glucoseTab() {
    return el("div.panel-stack", sourceCard(), rangesCard())
}

/**
 * Build the source selector and rebuild its credentials/help fields when the selected provider changes.
 * @returns {HTMLElement}
 */
function sourceCard() {
    // Build only the credentials and instructions relevant to the selected glucose provider.
    const body = reactive(["data_source"], () => {
        const src = form.get("data_source")
        // Parse the latest draft URL so editing one address component preserves the other components.
        const parts = [field("data_source", "Glucose data source", selectInput("data_source", SOURCES))]
        if (src === "nightscout") parts.push(nightscoutFields())
        if (src === "dexcom") parts.push(el("p.help", "Use the same credentials you use to log into the Dexcom app on your phone."), el("div.grid",
            field("dexcom_username", "Dexcom username", textInput("dexcom_username", { autocomplete: "username", placeholder: "Your Dexcom app login" })),
            field("dexcom_password", "Dexcom password", textInput("dexcom_password", { type: "password", autocomplete: "current-password", placeholder: "Your Dexcom app password" })),
            field("dexcom_server", "Dexcom server", selectInput("dexcom_server", DEXCOM_SERVERS))))
        if (src === "librelinkup") parts.push(el("div.grid",
            field("librelinkup_email", "LibreLink Up email", textInput("librelinkup_email", { type: "email", autocomplete: "username" })),
            field("librelinkup_password", "LibreLink Up password", textInput("librelinkup_password", { type: "password", autocomplete: "current-password" })),
            field("librelinkup_region", "LibreLink Up server", selectInput("librelinkup_region", LLU_REGIONS))), patientPicker())
        if (src === "medtrum") parts.push(el("div.grid",
            field("medtrum_email", "Medtrum email", textInput("medtrum_email", { type: "email", autocomplete: "username" })),
            field("medtrum_password", "Medtrum password", textInput("medtrum_password", { type: "password", autocomplete: "current-password" }))))
        if (src === "medtronic") parts.push(carelinkFields())
        if (src === "api") parts.push(el("div.notice.info", "Send readings to the clock with POST ", el("code", `${location.origin}/api/v1/entries`), " (see the project documentation)."))
        return el("div.stack", ...parts)
    })
    return card("Glucose data source", null, body, { id: "card_source" })
}

/**
 * Split the Nightscout URL into editable protocol, host, and port controls that update one stored URL.
 * Also expose the API secret and simplified-API switch.
 * @returns {HTMLElement}
 */
function nightscoutFields() {
    /**
     * Parse the latest draft URL so editing one address component preserves the other components.
     * @returns {NightscoutAddress}
     */
    const parts = () => parseNightscoutUrl(form.get("nightscout_url"))
    /**
     * Merge an edited URL component into the current address and write the rebuilt URL to the form.
     * @param {Partial<NightscoutAddress>} patch - Address components to replace.
     * @returns {void}
     */
    const write = patch => form.set("nightscout_url", buildNightscoutUrl({ ...parts(), ...patch }))
    const p0 = parts()
    const protocol = el("select", { id: "f_ns_protocol" }, new Option("HTTPS", "https"), new Option("HTTP", "http"))
    protocol.value = p0.protocol
    protocol.addEventListener("change", () => write({ protocol: protocol.value }))
    const host = el("input", { id: "f_ns_host", type: "text", placeholder: "mybloodsugar.heroku.com", autocomplete: "off", spellcheck: "false", autocapitalize: "off" })
    host.value = p0.host
    // Accept either a hostname or a pasted full URL and synchronize the separate address controls.
    host.addEventListener("input", () => {
        // Pasting a whole address fills all three parts.
        const pasted = /^https?:\/\//i.test(host.value.trim()) ? parseNightscoutUrl(host.value) : null
        if (pasted) { protocol.value = pasted.protocol; port.value = pasted.port; host.value = pasted.host; write(pasted) } else write({ host: host.value })
    })
    host.addEventListener("change", () => form.touch("ns_host"))
    const port = el("input", { id: "f_ns_port", type: "text", inputmode: "numeric", autocomplete: "off" })
    port.value = p0.port
    port.addEventListener("input", () => write({ port: port.value }))
    port.addEventListener("change", () => form.touch("ns_port"))
    return el("div.stack",
        el("div.grid",
            field("ns_protocol", "Protocol", protocol),
            field("ns_host", "Nightscout hostname", host, "Hostname, not URL."),
            field("ns_port", "Port (optional)", port)),
        field("api_secret", "API secret", textInput("api_secret", { type: "password" }), "Only needed when viewing Nightscout data is protected."),
        toggleRow("nightscout_simplified_api", "Use simplified API", "To be used with xDrip+ Open Web Service or similar."))
}

/**
 * CareLink's region and the clock's sign-in. CareLink signs in only in a browser, with a reCAPTCHA, so the clock
 * keeps no password: it is signed in once, and keeps itself signed in.
 * @returns {HTMLElement}
 */
function carelinkFields() {
    return el("div.stack",
        el("p.help", "Use a CareLink account for the clock alone: a care-partner account the patient invites in their app, or the patient's own. ",
            "A care-partner account stays signed in in one place only, so signing in with it on a phone signs the clock out."),
        el("div.grid", field("carelink_region", "CareLink region", selectInput("carelink_region", CARELINK_REGIONS))),
        carelinkSignInPanel())
}

/**
 * The clock's CareLink sign-in, once Medtronic CareLink is its active source: sign in, the patient to show, sign out.
 * @returns {HTMLElement}
 */
function carelinkSignInPanel() {
    return reactive(["ctx.status", "ctx.carelink"], () => {
        if (!(ui.status && ui.status.bgSource === "MEDTRONIC")) {
            return el("div.notice.info", "Save these settings first. Once the clock has restarted, sign in to CareLink here.")
        }
        const s = ui.carelink
        if (!s) { loadCarelink(); return el("p.help", { id: "carelink_panel" }, "Reading the clock's CareLink sign-in…") }
        const error = s.error ? el("div.notice.warn", s.error) : null
        if (s.signingIn) return el("div.stack", { id: "carelink_panel" }, el("p.help", "The clock is finishing the sign-in…"))
        if (s.signedIn) {
            const a = s.account
            const who = a && a.username ? `Signed in to CareLink as ${a.username}${a.role && a.role.startsWith("CARE_PARTNER") ? " (care partner)" : ""}.` : "Signed in to CareLink."
            const pick = a && a.patients && a.patients.length > 1
                ? field("carelink_patient_id", "Patient", selectInput("carelink_patient_id", a.patients.map(p => [p.patientId, p.name || p.patientId])), "Save to show this patient's readings.")
                : null
            return el("div.stack", { id: "carelink_panel" }, error, el("p", who), pick,
                el("div.row", el("button.btn.sm", { type: "button", onclick: carelinkSignOut }, "Sign out")))
        }
        return el("div.stack", { id: "carelink_panel" }, error,
            el("div.help",
                el("p", "CareLink's sign-in is more complex than most, so the clock can't do it by itself. Choose one of two ways:"),
                el("ul",
                    el("li", el("b", "Sign in to CareLink"), " opens CareLink's own sign-in page in a special window. It works on a phone or a computer, but it can be slow on phones, and its picture puzzle (reCAPTCHA) can take several tries."),
                    el("li", el("b", "On a computer"), ", you can also sign in in your own Chrome, following the steps under \"Sign in in your own browser instead\".")),
                el("p", "Either way, the clock keeps no password, only the sign-in.")),
            el("div.row", el("button.btn", { type: "button", id: "carelink_signin", onclick: carelinkHelperSignIn }, "Sign in to CareLink")),
            carelinkOwnBrowser())
    })
}

/**
 * The sign-in in the user's own browser, for those who would rather not use the helper: the browser's developer
 * tools show the address the sign-in ends at, which the clock takes pasted.
 * @returns {HTMLElement}
 */
function carelinkOwnBrowser() {
    const address = el("input", { id: "f_carelink_code", type: "text", autocomplete: "off", spellcheck: "false", autocapitalize: "off", placeholder: "com.medtronic.carepartner:/sso?code=…" })
    const msg = el("p.help")
    const open = async () => {
        const r = await api.carelinkSignIn()
        if (!r.ok) { msg.textContent = "The clock could not start a sign-in."; return }
        window.open(r.data.url, "_blank", "noopener")
        msg.textContent = "In the CareLink tab, open the developer tools' Network tab before you sign in."
    }
    const finish = async () => {
        const r = await api.carelinkCode(address.value.trim())
        if (!r.ok) { msg.textContent = (r.data && r.data.error) || "The clock did not take that address."; return }
        address.value = ""
        msg.textContent = "The clock is finishing the sign-in…"
        setTimeout(loadCarelink, 2000)
    }
    return el("details",
        el("summary", "Sign in in your own browser instead (advanced users, needs a computer)"),
        el("div.stack",
            el("ol.help",
                el("li", "Open the CareLink sign-in. In its tab, before you sign in, open the developer tools (F12) on the Network tab and tick Keep log."),
                el("li", "Sign in. At the end the browser offers to open an app, such as xdg-open: cancel. The address it wanted to open holds the sign-in."),
                el("li", "In the Network tab, filter for code=, right-click the address that starts with com.medtronic.carepartner:/sso, select Copy, then Copy URL. If there is no such address, the Location header of the last minimed.eu request holds it."),
                el("li", "Paste it below and finish.")),
            el("div.row", el("button.btn.sm", { type: "button", onclick: open }, "Open the CareLink sign-in")),
            field("carelink_code", "Address the sign-in ended at", address),
            el("div.row", el("button.btn.sm", { type: "button", onclick: finish }, "Finish sign-in")), msg))
}

/**
 * Start a sign-in and open it in the sign-in helper, which sends the browser back to the clock when it is done.
 * @returns {Promise<void>}
 */
async function carelinkHelperSignIn() {
    const r = await api.carelinkSignIn()
    if (!r.ok) { alert("The clock could not start a CareLink sign-in."); return }
    const back = `${location.origin}/api/carelink/callback`
    location.href = `${CARELINK_SIGN_IN_HELPER}/start?${new URLSearchParams({ auth: r.data.url, return: back })}`
}

/**
 * Sign the clock out of CareLink, after asking.
 * @returns {Promise<void>}
 */
async function carelinkSignOut() {
    if (!confirm("Sign the clock out of CareLink? It shows no readings until it is signed in again.")) return
    await api.carelinkSignOut()
    // The clock forgets the patient too; so does the page, or the next save would choose it again.
    const edits = form.saveJson()
    form.discard()
    const saved = form.saveJson()
    saved.carelink_patient_id = edits.carelink_patient_id = ""
    form.load(saved)
    form.edit(edits)
    setTimeout(loadCarelink, 2000)
}

/**
 * Read the clock's CareLink sign-in, and read it again every 10 seconds while the sign-in panel is shown.
 * @returns {Promise<void>}
 */
async function loadCarelink() {
    clearTimeout(ui.carelinkTimer)
    try {
        const r = await api.carelinkStatus()
        if (r.ok && r.data) {
            const before = JSON.stringify(ui.carelink)
            ui.carelink = r.data
            if (JSON.stringify(r.data) !== before) form.setCtx("carelink", Date.now())
        }
    } catch (e) { /* tried again below */ }
    ui.carelinkTimer = setTimeout(() => { if (document.getElementById("carelink_panel")) loadCarelink() }, 10000)
}

/**
 * Show patient selection only when the clock reports LibreLinkUp and multiple patients are available.
 * Request patient data lazily and rebuild the picker when status or patient context changes.
 * @returns {HTMLElement}
 */
function patientPicker() {
    // Request patient choices when needed and render a selector only if there is more than one patient.
    return reactive(["ctx.patients", "ctx.status"], () => {
        if (!(ui.status && ui.status.bgSource === "LIBRELINKUP")) return el("span", { hidden: true })
        if (!ui.patients) { loadPatients(); return el("span", { hidden: true }) }
        if (ui.patients.length <= 1) return el("span", { hidden: true })
        return field("librelinkup_patient_id", "Select patient", selectInput("librelinkup_patient_id",
            ui.patients.map(p => [p.patientId, `${p.firstName} ${p.lastName}`])))
    })
}

/**
 * Fetch patient choices while preventing overlapping loads, then notify the picker through form context.
 * Retry empty or failed replies up to five more times at ten-second intervals.
 * @param {number} [attempt=0] - Zero-based retry attempt.
 * @returns {Promise<void>}
 */
async function loadPatients(attempt = 0) {
    if (ui.patientsLoading) return
    ui.patientsLoading = true
    try {
        const r = await api.patients()
        if (r.ok && Array.isArray(r.data) && (r.data.length || attempt >= 5)) {
            ui.patients = r.data
            form.setCtx("patients", r.data.length)
            return
        }
    } catch (e) { /* retry below */ } finally { ui.patientsLoading = false }
    if (attempt < 5) setTimeout(() => loadPatients(attempt + 1), 10000)
}

/**
 * Build unit selection, glucose thresholds, the range visualization, and Nightscout import action.
 * Refresh displayed units and range proportions as the draft changes.
 * @returns {HTMLElement}
 */
function rangesCard() {
    const loadBtn = el("button.btn.sm", { type: "button", id: "load_from_ns", onclick: loadFromNightscout }, icon("download"), "Load from Nightscout")
    /**
     * Enable Nightscout range import only when Nightscout is the selected data source.
     * @returns {void}
     */
    const syncBtn = () => { loadBtn.disabled = form.get("data_source") !== "nightscout" }
    syncBtn()
    onChangeWhileAttached(loadBtn, k => { if (k === "data_source") syncBtn() })

    // The bar and the in-range text follow the limits and colors as they change.
    const colorKeys = BANDS.map(b => b.color)
    const swatch = key => COLOR_HEX[form.get(key)] || "transparent"
    const bar = el("div.bandbar", { "aria-hidden": "true" }, ...BANDS.map(() => el("i")))
    const normal = el("p.help")
    /**
     * Calculate color-band widths from ordered glucose limits, using equal widths for invalid ordering.
     * Update the displayed in-range values in the currently selected units.
     * @returns {void}
     */
    const drawBar = () => {
        const units = form.get("units")
        const lim = LIMIT_KEYS.map(k => form.get(k))
        const ordered = lim.every(isInt) && lim.every((v, i) => i === 0 || lim[i - 1] < v)
        const edges = ordered ? [40, ...lim.map(v => Math.min(400, Math.max(40, v))), 400] : [0, 1, 2, 3, 4, 5]
        const widths = edges.slice(1).map((v, i) => Math.max(v - edges[i], 4))
        const sum = widths.reduce((a, b) => a + b, 0)
        $$("i", bar).forEach((seg, i) => {
            seg.style.width = `${(widths[i] / sum) * 100}%`
            seg.style.background = swatch(BANDS[i].color)
        })
        normal.textContent = inRangeText(form.get("low_mgdl"), form.get("high_mgdl"), units)
    }
    drawBar()
    onChangeWhileAttached(bar, k => { if (LIMIT_KEYS.includes(k) || colorKeys.includes(k) || k === "units") drawBar() })

    // Each range shows its color; the pencil opens the color choice, which stays open while it is invalid.
    const bands = reactive(["units", "data_old_color", ...colorKeys], () => el("div.bands", ...BANDS.map(b => {
        const pick = selectInput(b.color, BAND_COLORS)
        pick.setAttribute("aria-label", `${b.name} color`)
        pick.hidden = !form.errors[b.color]
        const pencil = el("button.btn.ghost.icon", {
            type: "button", "aria-label": `Change ${b.name.toLowerCase()} color`, "aria-expanded": String(!pick.hidden),
            onclick: () => {
                pick.hidden = !pick.hidden
                pencil.setAttribute("aria-expanded", String(!pick.hidden))
                if (!pick.hidden) pick.focus()
            },
        }, icon("pencil"))
        return el("div.band", { dataset: { field: b.color } },
            el("div.band-top", el("i", { style: `background:${swatch(b.color)}` }), el("span", b.name), pencil),
            pick, el("p.err", { hidden: true }),
            b.limit ? field(b.limit, b.label, numberInput(b.limit, { units: form.get("units") })) : normal)
    })))
    return card("Glucose-related settings", null, el("div.stack",
        field("units", "Blood glucose units", segmented("units", UNITS, { label: "Blood glucose units" })), bar, bands),
        { aside: loadBtn, id: "card_ranges" })
}

/**
 * Fetch Nightscout status directly from the browser, adding a hashed API secret when configured.
 * Copy returned glucose thresholds into the draft and report import errors.
 * @returns {Promise<void>}
 */
async function loadFromNightscout() {
    const ns = parseNightscoutUrl(form.get("nightscout_url"))
    if (!ns.host) return toast("Please fill in the Nightscout hostname before loading the thresholds.", "warn")
    const btn = $("#load_from_ns")
    btn.disabled = true
    try {
        const headers = {}
        if (form.get("api_secret")) headers["api-secret"] = sha1Hex(form.get("api_secret"))
        const ctrl = new AbortController()
        const timer = setTimeout(() => ctrl.abort(), 10000)
        const res = await fetch(`${buildNightscoutUrl(ns)}api/v1/status.json`, { headers, signal: ctrl.signal })
        clearTimeout(timer)
        const data = res.ok ? await res.json() : null
        const t = data && data.settings && data.settings.thresholds
        if (!t) throw new Error(res.ok ? "no settings in the answer" : `HTTP ${res.status}`)
        const units = data.settings.units === "mmol" ? "mmol" : "mgdl"
        form.set("units", units)
        // Nightscout keeps its limits on the milder side (a reading at the target top is in range, one at
        // bgHigh is high, not urgent); the clock's limits start the next band, so each moves one step out.
        const pairs = [["low_urgent_mgdl", t.bgLow, -1], ["low_mgdl", t.bgTargetBottom, -1], ["high_mgdl", t.bgTargetTop, 1], ["high_urgent_mgdl", t.bgHigh, 1]]
        for (const [k, v, step] of pairs) if (isFinite(Number(v))) form.set(k, stepShown(Math.round(Number(v)), units, step))
        rerenderTab("glucose")
        toast("Blood glucose thresholds loaded from Nightscout. Save to keep them.")
    } catch (e) {
        toast(`Failed to load settings from Nightscout (${e.name === "AbortError" ? "no answer" : e.message}).`, "bad", 7000)
    } finally {
        btn.disabled = form.get("data_source") !== "nightscout"
    }
}

/**
 * ---------- Alarms ----------
 * Assemble the alarm cards and the intensive-mode switch shared by every alert.
 * @returns {HTMLElement}
 */
function alarmsTab() {
    return el("div.panel-stack",
        el("div.notice.info", icon("info"), el("div",
            el("b", "How alarms work. "),
            "The volume is moderate, so test each sound with Try on clock. An alarm beeps 2 times (high), 3 times (low) or 4 times (urgent low), or plays a rising three-note run 3 times (no data), then pauses for its repeat time; intensive mode keeps the high and low alerts beeping without a pause, while the no data alert keeps its repeat time. This continues until glucose is back in range, or for the no data alert until a new reading arrives, or until you press the clock's middle button to snooze, which shows SNOOZED for the snooze time. An alert with alert windows stays silent outside them.")),
        ...ALARMS.map(alarmCard),
        card("Repeat", null, el("div.stack",
            toggleRow("alarm_intensive_mode", "Intensive mode", "The high, low and urgent low alerts sound continuously until snoozed, instead of at their repeat time. The no data alert is not affected and keeps its own repeat time.")),
            { id: "card_repeat" }))
}

/**
 * Build one alarm's threshold, repeat, snooze, melody, preview, and time-window controls from its descriptor.
 * Disable settings when the alarm is off while keeping sound preview available.
 * @param {AlarmDescriptor} a - Alarm type and labels used to bind its settings.
 * @returns {HTMLElement}
 */
function alarmCard(a) {
    /**
     * Build the configuration key for a field belonging to this alarm type.
     * @param {string} s - Alarm field suffix, such as melody or enabled.
     * @returns {string}
     */
    const key = s => `alarm_${a.t}_${s}`
    const fs = el("fieldset")
    /**
     * A switched-off alarm's settings are disabled, but its sound can still be tried.
     * @returns {void}
     */
    const sync = () => {
        const off = !form.get(key("enabled"))
        fs.classList.toggle("off", off)
        $$("input,select,button", fs).forEach(x => { if (!x.dataset.alwaysOn) x.disabled = off })
        syncTiming()
    }
    /**
     * Intensive mode leaves no repeat time to choose, except for the no data alert, which it does not affect.
     * Otherwise each list offers only the choices that keep the snooze at least as long as the repeat time, so
     * snoozing never brings the alert back sooner.
     * @returns {void}
     */
    const syncTiming = () => {
        const intensive = followsIntensive(a, form.get("alarm_intensive_mode"))
        const repeat = $(`#${idFor(key("repeat_interval_seconds"))}`, fs), snooze = $(`#${idFor(key("snooze_interval"))}`, fs)
        if (intensive) repeat.disabled = true
        for (const o of repeat.options) o.disabled = !intensive && o.value !== "" && !snoozeCoversRepeat(form.get(key("snooze_interval")), o.value)
        for (const o of snooze.options) o.disabled = !intensive && o.value !== "" && !snoozeCoversRepeat(o.value, form.get(key("repeat_interval_seconds")))
    }

    // Rebuild alarm value controls when units change, using the same underlying mg/dl settings.
    const body = reactive(["units"], () => {
        const units = form.get("units")
        // Presets are the melody strings themselves; anything else is "Custom".
        const presets = [[a.defaultMelody, "Default"], ...MELODY_PRESETS.map(([n, m]) => [m, n]), ["custom", "Custom"]]
        const preset = el("select", { id: idFor(key("melody_preset")), "aria-label": `${a.name} alert sound` })
        for (const [v, n] of presets) preset.add(new Option(n, v))
        const melody = el("input", { id: idFor(key("melody")), type: "text", placeholder: a.defaultMelody, spellcheck: "false", autocomplete: "off", autocapitalize: "off" })
        melody.value = form.get(key("melody")) || ""
        /**
         * Match the melody text against known presets, selecting Custom when none matches.
         * @returns {void}
         */
        const syncPreset = () => { preset.value = presets.some(([v]) => v === melody.value.trim()) ? melody.value.trim() : "custom" }
        syncPreset()
        // Copy a chosen preset melody into the draft, or focus the text input for a custom melody.
        preset.addEventListener("change", () => {
            if (preset.value === "custom") return melody.focus()
            melody.value = preset.value
            form.set(key("melody"), melody.value)
            form.touch(key("melody"))
        })
        melody.addEventListener("input", () => { form.set(key("melody"), melody.value.trim()); syncPreset() })
        melody.addEventListener("change", () => form.touch(key("melody")))

        // Validate and play the current melody on the clock, reporting the response without saving settings.
        const tryIt = el("button.btn.sm", { type: "button", dataset: { alwaysOn: "1" }, onclick: async () => {
            if (!isValidRtttl(melody.value)) return toast("Please enter a valid RTTTL melody before testing.", "warn")
            try {
                const r = await api.tryAlarm(melody.value.trim())
                const ok = r.ok && r.data && r.data.status === "ok"
                toast(ok ? "You should hear the alert playing." : "Could not play the alert.", ok ? "ok" : "bad")
            } catch (e) { toast(e.message, "bad") }
        } }, icon("speaker"), "Try on clock")

        return el("div.stack.alarm-body",
            el("div.grid.align-start",
                a.minutes ? field(key("minutes"), a.compare, selectInput(key("minutes"), a.minutes, { numeric: true }))
                    : field(key("value"), a.compare, numberInput(key("value"), { units })),
                field(key("repeat_interval_seconds"), "Repeat every", selectInput(key("repeat_interval_seconds"), REPEATS, { numeric: true })),
                field(key("snooze_interval"), "Snooze for", selectInput(key("snooze_interval"), a.snoozes, { numeric: true }),
                    "At least the repeat time, so snoozing never brings the alert back sooner.")),
            field(key("melody"), "Alert sound", el("div.stack", el("div.row", preset, tryIt), melody), "Choose a sound or enter a custom RTTTL melody."),
            alertWindows(a))
    })
    fs.append(body)
    sync()
    onChangeWhileAttached(fs, k => {
        if (k === key("enabled") || k === "units" || k === "alarm_intensive_mode") sync()
        else if (k === key("repeat_interval_seconds") || k === key("snooze_interval")) syncTiming()
    })
    const about = a.minutes ? "Sounds when no new reading has arrived for this long, for example when the phone or uploader loses its connection, or the clock loses WiFi. Until the clock shows the last reading as old (When data is old, Display tab), its high or low alert sounds instead. Nothing sounds before the clock's first reading after it starts. Intensive mode does not apply: this alert always sounds at its repeat time." : null
    return el("section.card.alarm", { id: `card_alarm_${a.t}` }, toggleRow(key("enabled"), `${a.name} alert`, about), fs)
}

/**
 * Build each alarm's weekday and time windows from its draft array, with add/remove actions.
 * Write changes through the form and redraw rows to reflect updated days, times, and validity.
 * @param {AlarmDescriptor} a - Alarm type and labels used to bind its settings.
 * @returns {HTMLElement}
 */
function alertWindows(a) {
    const key = `alarm_${a.t}_alert_windows`
    const box = el("div.windows")
    /**
     * Copy this alarm's window array before editing, treating an absent array as empty.
     * @returns {AlertWindow[]}
     */
    const list = () => clone(form.get(key) || [])
    /**
     * Rebuild window controls, highlight incomplete windows, and disable them when the alarm is off.
     * @returns {void}
     */
    const draw = () => {
        box.replaceChildren(...list().map((w, i) => {
            /**
             * Merge changes into this window, validate through the form, and redraw the window list.
             * @param {Partial<AlertWindow>} patch - Row properties to replace in the copied array.
             * @returns {void}
             */
            const update = patch => { const next = list(); next[i] = { ...next[i], ...patch }; form.set(key, next); form.touch(key); draw() }
            const bad = !w.days || !w.from || !w.to || w.from === w.to
            const days = el("div.days", ...DAYS.map(([n, label]) => el("button", {
                type: "button", "aria-pressed": String(String(w.days || "").includes(String(n))),
                // Toggle the selected weekday in the window's stored day string and save it in sorted order.
                onclick: () => {
                    const set = new Set(String(list()[i].days || "").split("").filter(Boolean))
                    set.has(String(n)) ? set.delete(String(n)) : set.add(String(n))
                    update({ days: [...set].sort().join("") })
                },
            }, label)))
            const from = el("input", { type: "time", step: 60, "aria-label": "From" })
            const to = el("input", { type: "time", step: 60, "aria-label": "To" })
            from.value = w.from || ""
            to.value = w.to || ""
            from.addEventListener("change", () => update({ from: from.value }))
            to.addEventListener("change", () => update({ to: to.value }))
            return el(bad ? "div.window.invalid" : "div.window",
                el("div", days, el("div.times", from, el("span.muted", "to"), to)),
                // Remove this alert window from the draft and rebuild the remaining rows.
                el("button.btn.ghost.icon", { type: "button", "aria-label": "Remove alert window", onclick: () => { const next = list(); next.splice(i, 1); form.set(key, next); form.touch(key); draw() } }, icon("trash")))
        }))
        const off = !form.get(`alarm_${a.t}_enabled`)
        $$("input,button", box).forEach(x => { x.disabled = off })
    }
    draw()
    // Append an everyday 08:00–22:00 window and redraw the controls with validation feedback.
    const add = el("button.btn.sm", { type: "button", onclick: () => { form.set(key, [...list(), { days: "0123456", from: "08:00", to: "22:00" }]); form.touch(key); draw() } }, icon("plus"), "Add window")
    return el("div.field", { dataset: { field: key } },
        el("div.row.spread", el("span.label", "Alert windows"), add),
        box,
        el("p.help", `Leave this empty to alert at any time. With one or more windows the ${a.name} alert only sounds inside them. A window whose end time is earlier than its start time runs past midnight into the next morning, and the days you pick are the days it starts on.`),
        el("p.err", { hidden: true }))
}

/**
 * ---------- System ----------
 * Assemble network, hostname, authentication, and firmware-version cards for the system tab.
 * @returns {HTMLElement}
 */
function systemTab() {
    return el("div.panel-stack", wifiCard(), extraWifiCard(), hostnameCard(), lowBatteryCard(), loginCard(), backupCard(), versionCard(), logsCard())
}

/**
 * Build primary WiFi credentials and an open-network switch that clears/disables the password input.
 * @returns {HTMLElement}
 */
function wifiCard() {
    const open = el("input", { type: "checkbox", id: "f_open_network" })
    open.checked = form.ctx.openNetwork
    const pw = textInput("password", { type: "password", autocomplete: "new-password" })
    const warn = el("div.notice.warn", "An open WiFi network is not secure and not recommended. If the network has a captive portal (a page that opens when you join it, e.g. to enter an email), the clock will not be able to reach the internet.")
    /**
     * Disable password controls and show the warning while open-network mode is selected.
     * @returns {void}
     */
    const sync = () => { $("input", pw).disabled = open.checked; $("button", pw).disabled = open.checked; warn.hidden = !open.checked }
    /**
     * Clear the password when selecting an open network and update validation context and controls.
     * @returns {void}
     */
    const applyOpen = () => {
        if (open.checked) { $("input", pw).value = ""; form.set("password", "") }
        form.setCtx("openNetwork", open.checked)
        sync()
    }
    open.addEventListener("change", applyOpen)
    sync()
    const ssid = textInput("ssid", { maxlength: 32 })
    const networks = el("div.networks", { hidden: true, "aria-live": "polite" })
    const scan = el("button.btn", { type: "button" }, icon("wifi"), "Scan")
    onChangeWhileAttached(networks, k => { if (k === "ssid") markNetwork(networks) })
    // Fill the name from the chosen network and match the open-network switch to it.
    scan.addEventListener("click", () => scanNetworks(scan, networks, n => {
        ssid.value = n.ssid
        form.set("ssid", n.ssid)
        form.touch("ssid")
        if (open.checked !== n.open) { open.checked = n.open; applyOpen() }
        if (!n.open) $("input", pw).focus()
    }))
    // The list sits under the name, so on a phone it comes before the password: scan, choose, type.
    const ssidField = field("ssid", "WiFi network name (SSID)", el("div.input-group", ssid, scan))
    ssidField.append(networks)
    return card("Wireless network", null, el("div.stack",
        el("div.grid.align-start", ssidField, field("password", "WiFi password", pw)),
        el("label.check", open, "Open WiFi network (no password)"),
        warn,
        field("custom_mac", "Custom MAC address",
            textInput("custom_mac", { placeholder: "A4:83:E7:2B:10:9C", maxlength: 17, trim: true }),
            "If this network uses a captive portal that only lets known devices through, enter another device's MAC address here. Leave blank to use the clock's factory hardware MAC.")),
        { id: "card_wifi" })
}

/**
 * Mark the listed network whose name is in the SSID field.
 * @param {HTMLElement} list - Container of scanned-network buttons.
 * @returns {void}
 */
function markNetwork(list) {
    $$("button.network", list).forEach(b => b.setAttribute("aria-pressed", String(b.dataset.ssid === form.get("ssid"))))
}

/**
 * Turn a WiFi signal strength into the number of lit signal bars.
 * @param {number} rssi - Signal strength in dBm.
 * @returns {number} 1 (weak) to 3 (strong).
 */
function signalLevel(rssi) {
    return rssi >= -60 ? 3 : rssi >= -70 ? 2 : 1
}

/** Words for signal levels 1 to 3. */
const SIGNAL_WORDS = ["Weak", "Good", "Strong"]

/**
 * Draw three signal bars with the first `level` filled in cyan and the rest empty in gray.
 * @param {number} level - Lit bars, 1 to 3.
 * @returns {SVGSVGElement}
 */
function signalBars(level) {
    const svg = icon("")
    svg.classList.add("signal-bars")
    svg.setAttribute("stroke-width", "4")
    svg.replaceChildren(...["M6 20v-4", "M12 20v-9", "M18 20v-14"].map((d, i) => {
        const path = document.createElementNS("http://www.w3.org/2000/svg", "path")
        path.setAttribute("d", d)
        path.setAttribute("class", i < level ? "bar-on" : "bar-off")
        return path
    }))
    return svg
}

/** Scanned networks listed before the "Show all" button. */
const SHOWN_NETWORKS = 6

/**
 * Ask the clock for nearby networks and list them, strongest first, as buttons that call pick.
 * The same name from several access points is listed once, with its strongest signal.
 * @param {HTMLButtonElement} btn - Scan button, disabled while the scan runs.
 * @param {HTMLElement} list - Container for the results.
 * @param {(network: WifiNetwork) => void} pick - Called with the chosen network.
 * @returns {Promise<void>}
 */
async function scanNetworks(btn, list, pick) {
    btn.disabled = true
    list.hidden = false
    list.replaceChildren(el("p.help", "Scanning for networks…"))
    try {
        const best = new Map()
        for (const n of await api.scanWifi()) if (!best.has(n.ssid) || best.get(n.ssid).rssi < n.rssi) best.set(n.ssid, n)
        const found = [...best.values()].sort((a, b) => b.rssi - a.rssi)
        const rows = found.map(n => {
            const level = signalLevel(n.rssi)
            const check = icon("check")
            check.classList.add("network-check")
            return el("button.network", { type: "button", dataset: { ssid: n.ssid }, onclick: () => pick(n) },
                check,
                el("span.network-name", { title: n.ssid }, n.ssid),
                el("span.network-info", n.open ? [el("span.network-open", "Open"), "·"] : null,
                    el("span", SIGNAL_WORDS[level - 1]), signalBars(level)))
        })
        // A crowded building can list dozens; show the strongest few and keep the rest one tap away.
        const more = rows.length > SHOWN_NETWORKS ? el("button.btn.ghost.sm", {
            type: "button",
            onclick: () => { more.replaceWith(...rows.slice(SHOWN_NETWORKS)); markNetwork(list); rows[SHOWN_NETWORKS].focus() },
        }, `Show all ${rows.length} networks`) : null
        list.replaceChildren(...rows.slice(0, SHOWN_NETWORKS), more,
            el("p.help", found.length ? "Choose a network, or type its name above. The clock only sees 2.4 GHz networks."
                : "No networks found. The clock only sees 2.4 GHz networks; type the name above or scan again."))
        markNetwork(list)
    } catch (e) {
        list.replaceChildren(el("p.err", { role: "alert" }, e.message))
    } finally {
        btn.disabled = false
    }
}

/**
 * Build optional backup-network controls, showing fields appropriate to WPA-PSK or WPA-EAP.
 * @returns {HTMLElement}
 */
function extraWifiCard() {
    return card("Additional WiFi network", null, el("div.stack",
        toggleRow("additional_wifi_enable", "Use an additional WiFi network", "Tried when the main network can't be joined."),
        // Rebuild backup-network inputs when enabled or when its authentication method changes.
        reactive(["additional_wifi_enable", "additional_wifi_type"], () => {
            if (!form.get("additional_wifi_enable")) return el("span", { hidden: true })
            const type = form.get("additional_wifi_type")
            const known = type === "wpa_psk" || type === "wpa_eap"
            return el("div.grid",
                field("additional_wifi_type", "WiFi type", selectInput("additional_wifi_type", WIFI_TYPES)),
                known ? field("additional_ssid", "WiFi network name (SSID)", textInput("additional_ssid", { maxlength: 32 })) : null,
                type === "wpa_eap" ? field("additional_wifi_username", "WiFi username", textInput("additional_wifi_username")) : null,
                known ? field("additional_wifi_password", "WiFi password", textInput("additional_wifi_password", { type: "password", autocomplete: "new-password" })) : null)
        })), { id: "card_wifi2" })
}

/**
 * Build the custom-hostname switch and show its text input only when enabled.
 * @returns {HTMLElement}
 */
function hostnameCard() {
    return card("Custom hostname", null, el("div.stack",
        toggleRow("custom_hostname_enable", "Use a custom hostname", "The clock's name on your network, and the name of its setup WiFi network."),
        // Show the hostname input only while custom naming is enabled.
        reactive(["custom_hostname_enable"], () => form.get("custom_hostname_enable")
            ? el("div.grid", field("custom_hostname", "Custom hostname", textInput("custom_hostname")))
            : el("span", { hidden: true }))), { id: "card_hostname" })
}

/**
 * Build the switch for the optional low-battery beep.
 * @returns {HTMLElement}
 */
function lowBatteryCard() {
    return card("Low battery alert", null, toggleRow("low_battery_alert_enable", "Beep when the battery is low", "When on, the clock beeps every two minutes while the battery reads 5% or less."), { id: "card_low_battery" })
}

/**
 * Build web password protection controls and show the password field only when protection is enabled.
 * @returns {HTMLElement}
 */
function loginCard() {
    return card("Web interface authentication", null, el("div.stack",
        toggleRow("web_auth_enable", "Require a password to change settings", "Settings stay locked until someone unlocks them with this password; a login lasts 10 minutes."),
        // Show the password input only while web authentication is enabled.
        reactive(["web_auth_enable"], () => form.get("web_auth_enable")
            ? el("div.grid", field("web_auth_password", "Password", textInput("web_auth_password", { type: "password", autocomplete: "new-password", trim: true })))
            : el("span", { hidden: true }))), { id: "card_login" })
}

function backupCard() {
    const input = el("input", { type: "file", accept: ".json,application/json", hidden: true })
    input.addEventListener("change", () => loadSettingsFile(input))
    const network = el("input", { type: "checkbox", id: "f_file_network" })
    // A clock without WiFi settings is most likely being restored.
    network.checked = ui.fileNetwork != null ? ui.fileNetwork : !String(form.saved.ssid || "").trim()
    network.addEventListener("change", () => { ui.fileNetwork = network.checked })
    return card("Backup and restore", "Download the clock's settings, or load a file into this page to review and save. The file contains your WiFi and data source passwords, so keep it private.", el("div.stack",
        el("div.row",
            el("button.btn", { type: "button", onclick: downloadSettings }, icon("download"), "Download settings"),
            el("button.btn", { type: "button", onclick: () => input.click() }, icon("upload"), "Load a settings file"), input),
        el("label.check", network, "Also load the WiFi settings"),
        ui.fileReport), { id: "card_backup" })
}

async function downloadSettings() {
    const r = await api.loadConfig().catch(e => ({ ok: false, error: e }))
    if (r.status === 401) return
    if (!r.ok) return toast(r.error ? r.error.message : `The clock answered ${r.status}.`, "bad")
    const url = URL.createObjectURL(new Blob([JSON.stringify(r.data, null, 2)], { type: "application/json" }))
    const link = el("a", { href: url, download: "nightscout-clock-settings.json", hidden: true })
    document.body.append(link)
    link.click()
    link.remove()
    setTimeout(() => URL.revokeObjectURL(url), 10000)
}

// Fills the form from a file; nothing reaches the clock until Save.
async function loadSettingsFile(input) {
    const file = input.files[0]
    input.value = ""
    if (!file) return
    let data = null
    try { if (file.size < 64000) data = JSON.parse(await file.text()) } catch (e) { /* reported below */ }
    if (!data || typeof data !== "object" || Array.isArray(data)) {
        ui.fileReport = el("div.notice.bad", `${file.name} is not a clock settings file. Nothing was changed.`)
        return rerenderTab("system")
    }
    const network = $("#f_file_network").checked
    const { config, kept } = mergeSettingsFile(data, form.saved, { network, tzNames: ui.timezoneNames })
    const zone = (ui.timezones || []).find(z => z.name === config.tz)
    if (zone) config.tz_libc = zone.value
    form.edit(config)
    ui.fileReport = el(`div.notice.${kept.length ? "warn" : "ok"}`, `Loaded ${file.name}. `,
        kept.length ? `These settings kept the clock's value: ${kept.join(", ")}. ` : "",
        "Review the settings, then save.")
    renderAll()
}

/**
 * Build the firmware card: the clock's version, what nsclock.app offers, and installing from a file or
 * going back. app.js fills ui.versions; renderFirmware() redraws the card's body.
 * @returns {HTMLElement}
 */
function versionCard() {
    return card("Firmware", null, el("div.stack", { id: "fw_body" }, ...firmwareNodes()), { id: "card_version" })
}

const CHANGES_URL = "https://github.com/ktomy/nightscout-clock/tree/main?tab=readme-ov-file#changes"
// The largest firmware a slot holds (partitions.csv).
const FIRMWARE_SLOT_BYTES = 0x1F0000

/**
 * Name a firmware kind as the card shows it.
 * @param {boolean} debug - Whether it is the debug build.
 * @returns {string}
 */
const firmwareKind = debug => (debug ? "debug" : "release")

/**
 * The firmware card's contents from ui.versions.
 * @returns {Array<Node>}
 */
function firmwareNodes() {
    const v = ui.versions
    // After an installation the card describes the firmware that ran before; it acts again after a reload.
    const busy = !!v.busy || !!v.installed
    const current = v.current ? `${v.current}${v.debug == null ? "" : ` (${firmwareKind(v.debug)})`}` : "…"
    const published = v.published && (v.published.release || v.published.debug)
    const nodes = [el("dl.kv", el("dt", "Current version"), el("dd", current),
        el("dt", "Latest version"), el("dd", published || (v.offer ? "unknown" : "…")))]
    const o = v.offer
    // Installing it again stays possible: the failure may have been a power cut, or a fixed re-release.
    const failed = (version, debug) => v.failed && v.failed.version === version && (debug == null || v.failed.debug === debug)
    const failedNotice = () => el("div.notice.warn", `${v.failed.version} (${firmwareKind(v.failed.debug)}) failed to start on this clock, `
        + "which then went back to the version before it. Installing it again may fail the same way.")
    if (!o) {
        nodes.push(el("p.help", "Checking for updates…"))
    } else if (o.type === "update") {
        const kind = o.kinds.includes(v.kind) ? v.kind : o.defaultKind
        const select = el("select", { "aria-label": "Build to install", disabled: busy, onchange: e => { v.kind = e.target.value } },
            ...o.kinds.map(k => el("option", { value: k, selected: k === kind }, k === "release" ? "Release" : "Debug (with diagnostic logging)")))
        nodes.push(el("p.help", `Version ${o.version} is available. `,
            el("a", { href: CHANGES_URL, target: "_blank", rel: "noopener noreferrer" }, "Changes")),
        el("div.row", select,
            el("button.btn.primary", { type: "button", disabled: busy, onclick: () => installPublished(select.value) }, icon("download"), `Install ${o.version}`)))
        if (failed(o.version)) nodes.push(failedNotice())
    } else if (o.type === "switch") {
        // The same version as the other kind: worded and placed so it is never read as an update.
        nodes.push(el("p.help", "You are using the latest version."),
            el("div.row", el("button.btn", { type: "button", disabled: busy, onclick: () => installPublished(o.kind) }, `Switch to the ${o.kind} build`)),
            el("p.help", `Same version, ${o.version}, ${o.kind === "debug" ? "with" : "without"} diagnostic logging.`))
        if (failed(o.version, o.kind === "debug")) nodes.push(failedNotice())
    } else if (o.type === "latest") {
        nodes.push(el("p.help", "You are using the latest version."))
    } else if (o.type === "ahead") {
        nodes.push(el("p.help", `You are using version ${v.current}. nsclock.app has ${o.version}.`))
    } else {
        nodes.push(el("p.help", !v.current || v.debug == null ? "Could not read the clock's version." : "Could not check for updates."))
    }

    const input = el("input", { type: "file", accept: ".bin,application/octet-stream", hidden: true })
    input.addEventListener("change", () => installFile(input))
    const prev = v.previous
    nodes.push(el("div.row",
        el("button.btn", { type: "button", disabled: busy, onclick: () => input.click() }, icon("upload"), "Install from file…"), input,
        prev ? el("button.btn", { type: "button", disabled: busy, onclick: goBackFirmware }, `Go back to ${prev.version} (${firmwareKind(prev.debug)})`) : null))
    if (v.busy) {
        nodes.push(el("div.notice.info", el("div.stack.grow", el("span", { id: "fw_busy_text" }, v.busy.text),
            v.busy.fraction != null ? el("progress", { id: "fw_progress", max: 1, value: v.busy.fraction }) : null)))
    } else if (v.report) {
        nodes.push(v.report)
    }
    nodes.push(el("p.help", "While it installs, the clock shows UPDATE and does not read glucose or sound alarms, for about a minute. Settings are kept. A file must be NSClock firmware."))
    return nodes
}

/**
 * Redraw the firmware card if it is on the page.
 * @returns {void}
 */
function renderFirmware() {
    const body = $("#fw_body")
    if (body) body.replaceChildren(...firmwareNodes())
}

/**
 * Show what an installation is doing. Progress alone updates the bar in place, so the card is not
 * rebuilt for every uploaded chunk.
 * @param {string} text - What the clock or page is doing.
 * @param {?number} [fraction] - Uploaded fraction, 0 to 1, or null without a bar.
 * @returns {void}
 */
function setFirmwareBusy(text, fraction = null) {
    const v = ui.versions
    const bar = $("#fw_progress")
    const sameStep = v.busy && (v.busy.fraction == null) === (fraction == null)
    v.busy = { text, fraction }
    v.report = null
    if (sameStep && $("#fw_busy_text")) {
        $("#fw_busy_text").textContent = text
        if (bar && fraction != null) bar.value = fraction
        return
    }
    renderFirmware()
}

/**
 * End an installation and show its outcome.
 * @param {{ok: boolean, message?: string, error?: string}} result - Outcome.
 * @returns {void}
 */
function firmwareDone(result) {
    const v = ui.versions
    v.busy = null
    v.installed = result.ok
    v.report = result.ok
        ? el("div.notice.ok", el("div.stack.grow", el("span", `${result.message} Reload this page to use its settings page.`),
            el("div.row", el("button.btn.sm", { type: "button", onclick: () => location.reload() }, "Reload"))))
        : el("div.notice.bad", result.error)
    renderFirmware()
}

/**
 * Text for an installation step.
 * @param {'stopping' | 'uploading' | 'restarting'} phase - The step api.updateFirmware() reports.
 * @param {number} [value] - Uploaded fraction or elapsed seconds.
 * @param {string} label - The firmware being installed, such as "1.4.0 (release)".
 * @returns {string}
 */
function firmwarePhaseText(phase, value, label) {
    if (phase === "stopping") return "Preparing the clock for the update…"
    if (phase === "uploading") return `Sending ${label} to the clock… ${Math.round((value || 0) * 100)}%`
    return `The clock is restarting… ${value || 0} s`
}

/**
 * Download a build from nsclock.app, then install it.
 * @param {string} kind - "release" or "debug".
 * @returns {Promise<void>}
 */
async function installPublished(kind) {
    const v = ui.versions
    setFirmwareBusy(`Downloading ${v.published[kind]} (${kind}) from nsclock.app…`)
    const ctrl = new AbortController()
    const timer = setTimeout(() => ctrl.abort(), 120000)
    let bytes
    try {
        const res = await fetch(v.urls[kind], { cache: "no-store", signal: ctrl.signal })
        if (!res.ok) throw new Error(`nsclock.app answered ${res.status}.`)
        bytes = new Uint8Array(await res.arrayBuffer())
    } catch (e) {
        return firmwareDone({ ok: false, error: `Could not download the firmware. ${e.name === "AbortError" ? "The download took too long." : e.message} Nothing was changed.` })
    } finally {
        clearTimeout(timer)
    }
    await installFirmware(bytes, `the ${kind} build from nsclock.app`)
}

/**
 * Install a firmware file chosen on this device.
 * @param {HTMLInputElement} input - The file input.
 * @returns {Promise<void>}
 */
async function installFile(input) {
    const file = input.files[0]
    input.value = ""
    if (!file) return
    if (file.size > FIRMWARE_SLOT_BYTES) return firmwareDone({ ok: false, error: `${file.name} is too big for the clock. Nothing was changed.` })
    setFirmwareBusy(`Reading ${file.name}…`)
    let bytes
    try {
        bytes = new Uint8Array(await file.arrayBuffer())
    } catch (e) {
        return firmwareDone({ ok: false, error: `${file.name} could not be read. Nothing was changed.` })
    }
    await installFirmware(bytes, file.name)
}

/**
 * Check a firmware file here, so a wrong one never stops the clock, then install it.
 * @param {Uint8Array} bytes - The firmware.
 * @param {string} name - Where it came from, for messages.
 * @returns {Promise<void>}
 */
async function installFirmware(bytes, name) {
    const info = firmwareFileInfo(bytes)
    if (!info) return firmwareDone({ ok: false, error: `${name} is not NSClock firmware that this page can install. Nothing was changed.` })
    if (bytes.length > FIRMWARE_SLOT_BYTES) return firmwareDone({ ok: false, error: `${name} is too big for the clock. Nothing was changed.` })
    const label = `${info.version} (${firmwareKind(info.debug)})`
    const r = await api.updateFirmware(new Blob([bytes]), info,
        (phase, value) => setFirmwareBusy(firmwarePhaseText(phase, value, label), phase === "uploading" ? value : null))
    firmwareDone(r.ok ? { ok: true, message: `The clock now runs ${label}.` } : r)
}

/**
 * Restart the clock on the firmware the last update replaced.
 * @returns {Promise<void>}
 */
async function goBackFirmware() {
    const prev = ui.versions.previous
    const label = `${prev.version} (${firmwareKind(prev.debug)})`
    setFirmwareBusy(`Going back to ${label}…`)
    const r = await api.goBackFirmware(prev, (phase, seconds) => setFirmwareBusy(`The clock is restarting on ${label}… ${seconds || 0} s`))
    firmwareDone(r.ok ? { ok: true, message: `The clock now runs ${label}.` } : r)
}

/**
 * Download the clock's in-memory debug log for troubleshooting.
 * @returns {HTMLElement}
 */
function logsCard() {
    return card("Debug logs", "Download the clock's recent debug log for troubleshooting. The log can contain your data source passwords, API secrets, session tokens and glucose readings, so review it before sharing.", el("div.stack",
        el("div.row",
            el("button.btn", { type: "button", onclick: downloadDebugLogs }, icon("download"), "Download logs")),
        el("p.help", "Only the debug build records logs. The Firmware card above can install it.")), { id: "card_logs" })
}

async function downloadDebugLogs() {
    let text
    try { text = await api.downloadLogs() }
    catch (e) { return toast(e.message || "Could not download the logs.", "bad") }
    if (!text) return toast("This firmware keeps no log. Install the debug build from the Firmware card to record one.", "warn", 8000)
    const url = URL.createObjectURL(new Blob([text], { type: "text/plain" }))
    const link = el("a", { href: url, download: "nightscout-clock-logs.txt", hidden: true })
    document.body.append(link)
    link.click()
    link.remove()
    setTimeout(() => URL.revokeObjectURL(url), 10000)
}

// ---------- tabs ----------
const TABS = { display: displayTab, glucose: glucoseTab, alarms: alarmsTab, system: systemTab }
const ui = { tab: "display", timezones: null, timezoneNames: null, status: null, patients: null, patientsLoading: false, carelink: null, carelinkTimer: 0, versions: {}, fileNetwork: null, fileReport: null, openDrawers: new Set() }

/**
 * Replace one tab's contents using its builder and reapply visible validation errors.
 * @param {SettingsTab} name - Tab to render or select.
 * @returns {void}
 */
function rerenderTab(name) {
    const panel = $(`#tab_${name}`)
    if (!panel || !form.loaded) return
    panel.replaceChildren(TABS[name]())
    applyErrors(panel)
}
/**
 * Rebuild every settings tab from the current form, used after loading settings or discarding edits.
 * @returns {void}
 */
function renderAll() { Object.keys(TABS).forEach(rerenderTab) }

/**
 * Show only the chosen tab, update navigation accessibility state, and remember it for this browser session.
 * @param {SettingsTab} name - Tab to render or select.
 * @returns {void}
 */
function showTab(name) {
    ui.tab = name
    for (const n of Object.keys(TABS)) $(`#tab_${n}`).hidden = n !== name
    $$("[data-tab]").forEach(b => b.setAttribute("aria-selected", String(b.dataset.tab === name)))
    try { sessionStorage.setItem("tab", name) } catch (e) { /* private mode */ }
}
