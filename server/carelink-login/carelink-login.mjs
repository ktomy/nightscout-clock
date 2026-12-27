#!/usr/bin/env node
// The CareLink sign-in helper: runs Chrome on this server and streams it to the visitor's browser,
// so a person can sign in to Medtronic CareLink, reCAPTCHA included, for their clock from a phone.
//
// The clock's settings page opens /start?auth=<sign-in address>&return=<clock>/api/carelink/callback.
// The sign-in address is made by the clock and carries its PKCE challenge, so the code caught here
// is useless without the verifier that never leaves the clock. When CareLink redirects to
// com.medtronic.carepartner:/sso?code=..., the visitor's browser goes to the return address with
// the code and state, and the Chrome is closed. The helper keeps nothing; it logs no addresses.
//
// What a visitor can reach is the stream of one Chrome tab, which they drive with taps, text and three
// keys. The tab may open only CareLink's sign-in, the reCAPTCHA in it may load only its own pages,
// other windows are closed, and the whole browser reaches only the hosts of the sign-in (PROXY_BYPASS).
// Only the browser that started a session can watch or drive it (its cookie), so a link to someone
// else's session is no use.
//
// No npm packages: Node's own http, and Chrome's DevTools Protocol over a pipe. See README.md for
// running it.
import { spawn } from 'node:child_process';
import { randomBytes, timingSafeEqual } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import http from 'node:http';
import { tmpdir } from 'node:os';
import { join } from 'node:path';

const PORT = Number(process.env.PORT || 8790);
const HOST = process.env.HOST || '127.0.0.1';
const CHROME = process.env.CHROME || '/usr/bin/google-chrome';
// A sign-in ends after 10 minutes, 4 minutes without input, or a minute without anyone watching it,
// so an abandoned one frees its Chrome soon. A visitor (an IPv4 address or an IPv6 /64) may start 12
// an hour.
const SESSION_TTL_MS = 10 * 60 * 1000;
const IDLE_MS = 4 * 60 * 1000;
const UNWATCHED_MS = 60 * 1000;
const STARTS_PER_HOUR = 12;
const MAX_SESSIONS = Number(process.env.MAX_SESSIONS || 3);
// Behind a reverse proxy, the visitor's address is in X-Forwarded-For.
const TRUST_PROXY = process.env.TRUST_PROXY === '1';
// Extra Chrome flags, such as --no-sandbox where Chrome runs as root.
const CHROME_FLAGS = (process.env.CHROME_FLAGS || '').split(' ').filter(Boolean);
// The tab may open pages of CareLink only; frames in it may also open the reCAPTCHA's.
const PAGE_DOMAINS = ['minimed.eu', 'minimed.com'];
const RECAPTCHA_HOSTS = ['www.recaptcha.net', 'www.google.com'];
// Every host the sign-in loads from, found by loading it. Chrome sends everything else to a proxy
// that does not exist, so no page, frame, window or script can reach another address, this server's
// own services included.
const PROXY_BYPASS = ['*.minimed.eu', '*.minimed.com', 'cdn.auth0.com', 'www.recaptcha.net', 'www.google.com',
    'www.gstatic.com', 'fonts.gstatic.com', 'fonts.googleapis.com'];
const CALLBACK_PATH = '/api/carelink/callback';
const AUTH_HOSTS = ['carelink-login.minimed.eu', 'carelink-login.minimed.com'];
const REDIRECT_PREFIX = 'com.medtronic.carepartner:/sso';
const UA = 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) ' +
    'Chrome/140.0.0.0 Mobile Safari/537.36';

const sessions = new Map();

// One line per event, `event key=value ...`, to the journal (`journalctl -u carelink-login`). Never
// the sign-in address, the code, cookies or anything typed; pages only by host.
function log(event, fields = {}) {
    const kv = Object.entries(fields).map(([k, v]) => `${k}=${String(v).replace(/\s+/g, '_')}`);
    console.log([event, ...kv].join(' '));
}

const recentStarts = new Map();

// Only sign-ins that start count, so waiting for a free browser costs nothing.
function tooManyStarts(visitor) {
    const now = Date.now();
    const times = (recentStarts.get(visitor) || []).filter((t) => now - t < 3600 * 1000);
    recentStarts.set(visitor, times);
    return times.length >= STARTS_PER_HOUR;
}

function noteStart(visitor) {
    recentStarts.get(visitor).push(Date.now());
}

// Requests for a session without its cookie: someone else's link, or guessing. Logged once a minute
// per address with a count.
const denials = new Map();

function logDenied(ip, path, known) {
    const d = denials.get(ip) || { n: 0, at: 0 };
    d.n++;
    denials.set(ip, d);
    if (Date.now() - d.at >= 60 * 1000) {
        log('denied', { ip, path, session: known ? 'exists' : 'unknown', count: d.n });
        d.n = 0;
        d.at = Date.now();
    }
}

setInterval(() => {
    const now = Date.now();
    for (const [k, v] of recentStarts) if (!v.some((t) => now - t < 3600 * 1000)) recentStarts.delete(k);
    for (const [k, d] of denials) if (now - d.at > 3600 * 1000) denials.delete(k);
}, 10 * 60 * 1000).unref();

function validAuthUrl(s) {
    try {
        const u = new URL(s);
        return u.protocol === 'https:' && AUTH_HOSTS.includes(u.hostname) && u.pathname === '/authorize' &&
            u.searchParams.get('redirect_uri') === REDIRECT_PREFIX &&
            u.searchParams.get('code_challenge_method') === 'S256' && !!u.searchParams.get('code_challenge');
    } catch {
        return false;
    }
}

// Endings home routers give their devices; none can be registered in public DNS.
const LOCAL_SUFFIXES = ['local', 'lan', 'home', 'home.arpa', 'internal', 'localdomain', 'fritz.box'];

// The code goes only to a clock on the visitor's own network: a private address, a name without
// dots or one ending in LOCAL_SUFFIXES. A link that sends it anywhere else would hand someone's
// sign-in to whoever made the link.
function validReturnUrl(s) {
    try {
        const u = new URL(s);
        if (!['http:', 'https:'].includes(u.protocol) || u.pathname !== CALLBACK_PATH || u.search || u.username) {
            return false;
        }
        const h = u.hostname;
        const ip = h.match(/^(\d+)\.(\d+)\.(\d+)\.(\d+)$/);
        if (ip) {
            const [a, b] = [Number(ip[1]), Number(ip[2])];
            return a === 10 || (a === 172 && b >= 16 && b <= 31) || (a === 192 && b === 168) || (a === 169 && b === 254);
        }
        // A name without dots, or one under a suffix that public DNS never delegates.
        const labels = h.toLowerCase().split('.');
        if (!labels.every((l) => /^[a-z0-9-]+$/.test(l))) return false;
        return labels.length === 1 || LOCAL_SUFFIXES.some((x) => h.toLowerCase().endsWith(`.${x}`));
    } catch {
        return false;
    }
}

function hostOf(url) {
    try {
        return new URL(url).host || url.split(':')[0];
    } catch {
        return '?';
    }
}

function allowedNavigation(url, mainFrame) {
    try {
        const u = new URL(url);
        if (u.protocol !== 'https:') return false;
        if (PAGE_DOMAINS.some((d) => u.hostname === d || u.hostname.endsWith('.' + d))) return true;
        return !mainFrame && RECAPTCHA_HOSTS.includes(u.hostname) && u.pathname.startsWith('/recaptcha/');
    } catch {
        return false;
    }
}

function cookieOf(req, name) {
    for (const part of (req.headers.cookie || '').split(';')) {
        const [k, ...v] = part.trim().split('=');
        if (k === name) return v.join('=');
    }
    return '';
}

function sameSecret(a, b) {
    const x = Buffer.from(a);
    const y = Buffer.from(b);
    return x.length === y.length && timingSafeEqual(x, y);
}

function addressOf(req) {
    const forwarded = TRUST_PROXY && req.headers['x-forwarded-for'];
    return (forwarded ? forwarded.split(',')[0].trim() : req.socket.remoteAddress) || '?';
}

// An IPv6 visitor is its /64: one connection gets a whole network of addresses.
function visitorOf(ip) {
    if (!ip.includes(':') || ip.includes('.')) return ip.replace(/^::ffff:/, '');
    const [head, tail = ''] = ip.split('::');
    const h = head ? head.split(':') : [];
    const t = tail ? tail.split(':') : [];
    const groups = [...h, ...Array(Math.max(0, 8 - h.length - t.length)).fill('0'), ...t];
    return groups.slice(0, 4).map((g) => g.toLowerCase().replace(/^0+(?=.)/, '')).join(':') + '::/64';
}

// The DevTools Protocol on Chrome's file descriptors 3 (to Chrome) and 4 (from Chrome), messages
// ended by a NUL: no port that another process or another session could connect to.
class Cdp {
    constructor(toChrome, fromChrome) {
        this.out = toChrome;
        this.id = 0;
        this.pending = new Map();
        this.handlers = new Map();
        this.closed = false;
        let buffered = '';
        fromChrome.setEncoding('utf8');
        fromChrome.on('data', (chunk) => {
            buffered += chunk;
            let end;
            while ((end = buffered.indexOf('\0')) >= 0) {
                const text = buffered.slice(0, end);
                buffered = buffered.slice(end + 1);
                this.receive(JSON.parse(text));
            }
        });
        fromChrome.on('error', () => {});
        toChrome.on('error', () => {});
    }
    receive(msg) {
        if (msg.id && this.pending.has(msg.id)) {
            const { res, rej } = this.pending.get(msg.id);
            this.pending.delete(msg.id);
            msg.error ? rej(new Error(msg.error.message)) : res(msg.result);
        } else if (msg.method && !this.closed) {
            const h = this.handlers.get(msg.method);
            if (h) h(msg.params, msg.sessionId);
        }
    }
    send(method, params = {}, sessionId) {
        if (this.closed) return Promise.reject(new Error('browser closed'));
        const id = ++this.id;
        this.out.write(JSON.stringify({ id, method, params, sessionId }) + '\0');
        return new Promise((res, rej) => this.pending.set(id, { res, rej }));
    }
    on(method, fn) {
        this.handlers.set(method, fn);
    }
    close() {
        this.closed = true;
        for (const { rej } of this.pending.values()) rej(new Error('browser closed'));
        this.pending.clear();
    }
}

class Session {
    constructor(authUrl, returnUrl, width, height, visitor, ip) {
        this.visitor = visitor;
        this.ip = ip;
        this.started = Date.now();
        this.lastInput = this.started;
        this.lastWatched = this.started;
        this.short = '';
        this.id = randomBytes(18).toString('base64url');
        this.short = this.id.slice(0, 6);
        // Held in the starting browser's cookie, and needed to watch or drive the session.
        this.key = randomBytes(24).toString('base64url');
        this.authUrl = authUrl;
        this.returnUrl = returnUrl;
        this.width = Math.max(320, Math.min(width, 800));
        this.height = Math.max(480, Math.min(height, 1200));
        this.clients = new Set();
        this.lastFrame = null;
        this.done = null;
        this.timer = setTimeout(() => this.close('timeout'), SESSION_TTL_MS);
        this.idleTimer = setInterval(() => {
            const now = Date.now();
            if (this.clients.size) this.lastWatched = now;
            else if (now - this.lastWatched > UNWATCHED_MS) this.close('left');
            if (now - this.lastInput > IDLE_MS) this.close('idle');
        }, 5000);
    }

    seconds() {
        return Math.round((Date.now() - this.started) / 1000);
    }

    async start() {
        this.profile = mkdtempSync(join(tmpdir(), 'cl-login-'));
        this.chrome = spawn(CHROME, [
            '--headless=new', '--remote-debugging-pipe',
            `--user-data-dir=${this.profile}`, '--no-first-run', '--no-default-browser-check',
            '--disable-extensions', '--disable-sync', '--disable-background-networking',
            '--lang=en-US', `--user-agent=${UA}`, `--window-size=${this.width},${this.height}`,
            '--proxy-server=http://127.0.0.1:9', `--proxy-bypass-list=<-loopback>;${PROXY_BYPASS.join(';')}`,
            '--force-webrtc-ip-handling-policy=disable_non_proxied_udp',
            ...CHROME_FLAGS, 'about:blank',
        ], { stdio: ['ignore', 'ignore', 'ignore', 'pipe', 'pipe'], detached: true });
        this.chrome.on('exit', () => this.close('chrome exited'));
        this.chrome.on('error', () => this.close('chrome did not start'));
        this.cdp = new Cdp(this.chrome.stdio[3], this.chrome.stdio[4]);
        await this.cdp.send('Browser.setDownloadBehavior', { behavior: 'deny' });
        const { targetId } = await this.cdp.send('Target.createTarget', { url: 'about:blank' });
        this.targetId = targetId;
        // Any other window, such as one a link opens, is closed: only this tab is streamed and filtered.
        this.cdp.on('Target.targetCreated', ({ targetInfo: t }) => {
            if (t.type === 'page' && t.targetId !== this.targetId) {
                if (t.url !== 'about:blank') log('window-closed', { s: this.short, host: hostOf(t.url) });
                this.cdp.send('Target.closeTarget', { targetId: t.targetId }).catch(() => {});
            }
        });
        await this.cdp.send('Target.setDiscoverTargets', { discover: true });
        const { sessionId } = await this.cdp.send('Target.attachToTarget', { targetId, flatten: true });
        this.sid = sessionId;
        const s = (m, p) => this.cdp.send(m, p, sessionId);
        await s('Emulation.setDeviceMetricsOverride', {
            width: this.width, height: this.height, deviceScaleFactor: 1, mobile: true,
        });
        await s('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 1 });
        // Pages outside the sign-in are refused, and the redirect to the app's address is caught in
        // the answers of the sign-in host.
        await s('Fetch.enable', {
            patterns: [
                { urlPattern: '*', resourceType: 'Document', requestStage: 'Request' },
                ...AUTH_HOSTS.map((h) => ({ urlPattern: `https://${h}/*`, requestStage: 'Response' })),
            ],
        });
        this.cdp.on('Fetch.requestPaused', (p) => this.onPaused(p).catch((e) => log('error', { message: e.message })));
        this.cdp.on('Page.screencastFrame', (p) => {
            this.lastFrame = p.data;
            this.send(`event: frame\ndata: ${p.data}\n\n`);
            s('Page.screencastFrameAck', { sessionId: p.sessionId }).catch(() => {});
            this.updateFields();
        });
        await s('Page.enable');
        await s('Page.startScreencast', {
            format: 'jpeg', quality: 70, maxWidth: this.width, maxHeight: this.height,
        });
        await s('Page.navigate', { url: this.authUrl });
        log('start', { s: this.short, ip: this.ip, region: hostOf(this.authUrl).endsWith('.eu') ? 'eu' : 'us',
            sessions: sessions.size });
    }

    async onPaused(p) {
        const s = (m, a) => this.cdp.send(m, a, this.sid);
        if (p.responseStatusCode === undefined && p.responseErrorReason === undefined) {
            if (!allowedNavigation(p.request.url, p.frameId === this.targetId)) {
                log('blocked', { s: this.short, host: hostOf(p.request.url),
                    frame: p.frameId === this.targetId ? 'page' : 'frame' });
                await s('Fetch.failRequest', { requestId: p.requestId, errorReason: 'BlockedByClient' }).catch(() => {});
                return;
            }
            await s('Fetch.continueRequest', { requestId: p.requestId }).catch(() => {});
            return;
        }
        const loc = (p.responseHeaders || []).find((h) => h.name.toLowerCase() === 'location');
        if (p.responseStatusCode >= 300 && p.responseStatusCode < 400 && loc &&
            loc.value.startsWith(REDIRECT_PREFIX)) {
            const q = new URL(loc.value.replace(REDIRECT_PREFIX, 'https://x/sso')).searchParams;
            const code = q.get('code');
            const state = q.get('state') || '';
            await s('Fetch.fulfillRequest', {
                requestId: p.requestId, responseCode: 200,
                responseHeaders: [{ name: 'Content-Type', value: 'text/html' }],
                body: Buffer.from('<h2 style="font-family:sans-serif">Signed in.</h2>').toString('base64'),
            }).catch(() => {});
            if (code) {
                const u = new URL(this.returnUrl);
                u.searchParams.set('code', code);
                u.searchParams.set('state', state);
                this.finish(u.toString());
            }
            return;
        }
        await s('Fetch.continueRequest', { requestId: p.requestId }).catch(() => {});
    }

    finish(url) {
        this.done = url;
        this.send(`event: done\ndata: ${JSON.stringify(url)}\n\n`);
        log('signed-in', { s: this.short, ip: this.ip, after: `${this.seconds()}s` });
        setTimeout(() => this.close('done'), 2000);
    }

    send(text) {
        for (const c of this.clients) if (!c.writableEnded) c.write(text);
    }

    // Where the page's text fields are, after the picture changes: the visitor's page opens the phone's
    // keyboard only for a tap on one, not for the reCAPTCHA's pictures. Fields inside frames, such as
    // the reCAPTCHA's own, are not seen.
    updateFields() {
        if (this.fieldsPending || this.closed) return;
        this.fieldsPending = true;
        setTimeout(async () => {
            this.fieldsPending = false;
            if (this.closed) return;
            try {
                const r = await this.cdp.send('Runtime.evaluate', { expression: FIELDS_SCRIPT, returnByValue: true }, this.sid);
                const value = r.result && r.result.value;
                // Numbers only, whatever the page's own scripts did.
                const fields = (Array.isArray(value) ? value : []).slice(0, 20)
                    .filter((f) => Array.isArray(f) && f.length === 4 && f.every((n) => Number.isFinite(n)))
                    .map((f) => f.map((n) => Math.round(n)));
                const json = JSON.stringify(fields);
                if (json !== this.fieldsJson) {
                    this.fieldsJson = json;
                    this.send(`event: fields\ndata: ${json}\n\n`);
                }
            } catch {
                // A page that is navigating away has no fields to report.
            }
        }, 300);
    }

    async input(ev) {
        this.lastInput = Date.now();
        const s = (m, p) => this.cdp.send(m, p, this.sid);
        const num = (v, max) => Math.max(-max, Math.min(max, Math.round(Number(v) || 0)));
        if (ev.t === 'tap') {
            const x = num(ev.x, this.width);
            const y = num(ev.y, this.height);
            await s('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
            await s('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 });
            await s('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
        } else if (ev.t === 'wheel') {
            await s('Input.dispatchMouseEvent', {
                type: 'mouseWheel', x: num(ev.x, this.width), y: num(ev.y, this.height), deltaX: 0,
                deltaY: num(ev.dy, 5000),
            });
        } else if (ev.t === 'text' && typeof ev.text === 'string') {
            await s('Input.insertText', { text: ev.text.slice(0, 200) });
        } else if (ev.t === 'key' && ['Backspace', 'Enter', 'Tab'].includes(ev.key)) {
            const codes = { Backspace: 8, Enter: 13, Tab: 9 };
            const base = { key: ev.key, code: ev.key, windowsVirtualKeyCode: codes[ev.key] };
            await s('Input.dispatchKeyEvent', { type: 'rawKeyDown', ...base });
            if (ev.key === 'Enter') await s('Input.dispatchKeyEvent', { type: 'char', text: '\r', ...base });
            await s('Input.dispatchKeyEvent', { type: 'keyUp', ...base });
        }
    }

    close(why) {
        if (this.closed) return;
        this.closed = true;
        clearTimeout(this.timer);
        clearInterval(this.idleTimer);
        if (this.short) log('end', { s: this.short, ip: this.ip, why, after: `${this.seconds()}s` });
        if (!this.done) this.send(`event: closed\ndata: ${JSON.stringify(why)}\n\n`);
        for (const c of this.clients) c.end();
        this.clients.clear();
        this.cdp?.close();
        // Chrome leads its own process group: kill its renderers and helpers with it.
        try {
            if (this.chrome?.pid) process.kill(-this.chrome.pid, 'SIGKILL');
        } catch {
            try {
                this.chrome?.kill('SIGKILL');
            } catch {}
        }
        if (this.profile) setTimeout(() => rmSync(this.profile, { recursive: true, force: true }), 1000);
        sessions.delete(this.id);
    }
}

// The text fields of the sign-in page that a tap can type into, as [left, top, width, height].
const FIELDS_SCRIPT = `(() => {
    const out = [];
    for (const e of document.querySelectorAll('input, textarea, [contenteditable]')) {
        if (e.tagName === 'INPUT' && /^(checkbox|radio|button|submit|reset|image|file|range|color|hidden)$/.test(e.type)) continue;
        if (e.disabled || e.readOnly) continue;
        if (e.tagName !== 'INPUT' && e.tagName !== 'TEXTAREA' && !e.isContentEditable) continue;
        const r = e.getBoundingClientRect();
        if (r.width >= 1 && r.height >= 1) out.push([r.left, r.top, r.width, r.height]);
    }
    return out;
})()`;

const PAGE = `<!DOCTYPE html><html><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1,maximum-scale=1,user-scalable=no">
<title>CareLink sign-in</title>
<style>
html,body{margin:0;background:#222;color:#eee;font-family:sans-serif;height:100%;overflow:hidden}
#bar{min-height:28px;line-height:18px;font-size:13px;padding:5px 8px;box-sizing:border-box;background:#333}
#c{display:block;touch-action:none;background:#fff}
#k{position:fixed;left:0;bottom:0;width:1px;height:1px;padding:0;border:0;opacity:0;font-size:16px}
#bar p{margin:4px 0}#bar a{color:#9cf}
#bar button{margin:4px 8px 4px 0;padding:6px 14px;font-size:14px;border:0;border-radius:4px;background:#36c;color:#fff}
</style></head><body>
<div id="bar">Starting a browser...</div><canvas id="c"></canvas><input id="k" autocomplete="off"
 autocapitalize="none" autocorrect="off" spellcheck="false">
<script>
const bar = document.getElementById('bar'), c = document.getElementById('c'), k = document.getElementById('k')
const ctx = c.getContext('2d')
const W = Math.min(innerWidth, 800), H = Math.min(innerHeight - 46, 1200)
const ISSUES = 'https://github.com/ktomy/nightscout-clock/issues'
let sid = null
let retryTimer = null
function line(text) { const p = document.createElement('p'); p.textContent = text; return p }
function button(text, onclick) {
    const b = document.createElement('button'); b.textContent = text; b.onclick = onclick; return b
}
// Says what went wrong and what to do; with a code, how to report it if it keeps happening.
function problem(text, code, action) {
    clearTimeout(retryTimer)
    c.style.display = 'none'
    bar.replaceChildren(line(text))
    if (action) bar.append(button(action[0], action[1]))
    if (code) {
        const when = new Date().toISOString().slice(0, 16).replace('T', ' ') + ' UTC'
        const p = line('If nothing helps, open an issue on ')
        const a = document.createElement('a'); a.href = ISSUES; a.target = '_blank'; a.textContent = 'GitHub'
        p.append(a, ' and write: "CareLink sign-in: I got error ' + code + ' at ' + when + '".')
        bar.append(p)
    }
}
// The clock's sign-in link, kept so that a new attempt needs no trip back to the clock.
function startAgain() {
    const auth = sessionStorage.getItem('auth'), ret = sessionStorage.getItem('return')
    if (!auth || !ret) { problem("Start the sign-in again from your clock's settings page."); return }
    location.href = 'start?' + new URLSearchParams({ auth: auth, return: ret })
}
async function refused(r) {
    let why = ''
    try { why = (await r.json()).error || '' } catch {}
    const code = 'E' + r.status + (why ? '-' + why : '')
    if (why === 'busy') {
        let wait = 15
        const tick = () => {
            problem('The sign-in server is busy with other sign-ins. Trying again in ' + wait + ' s.', code,
                ['Try again now', () => location.reload()])
            if (wait-- <= 0) location.reload(); else retryTimer = setTimeout(tick, 1000)
        }
        return tick()
    }
    if (why === 'too-many') {
        return problem('Too many sign-ins from your network in the last hour. Try again later.', code,
            ['Try again', () => location.reload()])
    }
    if (r.status === 429) {
        return problem('Too many attempts in a minute. Wait a minute, then try again.', null,
            ['Try again', () => location.reload()])
    }
    if (why === 'not-carelink' || why === 'return-not-local') {
        return problem(why === 'return-not-local'
            ? "The clock must be on your home network, at an address such as 192.168.1.20. If you opened " +
              "the clock's settings page by a name, open it by the clock's IP address instead (the clock " +
              "shows it when it joins your WiFi) and start the sign-in again."
            : "This is not a sign-in link from a clock. Start the sign-in from your clock's settings page.", code)
    }
    problem('The sign-in server is not working right now. Try again in a few minutes.', code,
        ['Try again', () => location.reload()])
}
const ENDED = {
    timeout: 'The sign-in took longer than 10 minutes and was ended.',
    idle: 'The sign-in was ended after 4 minutes without input.',
    left: 'The sign-in was ended because this page was in the background for over a minute.',
    replaced: 'You started another sign-in, which replaced this one.',
}
function post(ev) {
    if (!sid) return
    fetch('input?s=' + sid, { method: 'POST', headers: { 'Content-Type': 'application/json' }, body: JSON.stringify(ev) })
}
async function start() {
    const q = new URLSearchParams(location.search)
    // After a reload the page has only the session in its address, and joins it again.
    sid = q.get('s')
    if (!sid) {
        // A reload while waiting for a free browser comes back here with the same link.
        if (q.get('auth')) { sessionStorage.setItem('auth', q.get('auth')); sessionStorage.setItem('return', q.get('return')) }
        let r
        try {
            r = await fetch('session', { method: 'POST', headers: { 'Content-Type': 'application/json' },
                body: JSON.stringify({ auth: q.get('auth'), return: q.get('return'), w: W, h: H }) })
        } catch {
            return problem('Could not reach the sign-in server. Check your internet connection and try again.',
                'E-network', ['Try again', () => location.reload()])
        }
        if (!r.ok) return refused(r)
        sid = (await r.json()).id
        sessionStorage.setItem('clock', new URL(q.get('return')).host)
        history.replaceState(null, '', '?s=' + sid)
    }
    bar.textContent = 'Sign in to CareLink below, then back to your clock at ' + (sessionStorage.getItem('clock') || '?')
    const es = new EventSource('events?s=' + sid)
    es.addEventListener('frame', (e) => {
        const img = new Image()
        img.onload = () => {
            if (c.width !== img.width) { c.width = img.width; c.height = img.height }
            ctx.drawImage(img, 0, 0)
        }
        img.src = 'data:image/jpeg;base64,' + e.data
    })
    es.addEventListener('fields', (e) => { fields = JSON.parse(e.data) })
    es.addEventListener('done', (e) => { es.close(); bar.textContent = 'Signed in, returning...'; location.href = JSON.parse(e.data) })
    es.addEventListener('closed', (e) => {
        es.close()
        const why = JSON.parse(e.data)
        if (ENDED[why]) problem(ENDED[why], null, ['Start again', startAgain])
        else problem('The sign-in stopped unexpectedly.', 'E-ended-' + why.replace(/\s+/g, '-'), ['Start again', startAgain])
    })
    es.onerror = () => {
        if (es.readyState === EventSource.CLOSED) {
            problem('This sign-in has ended or is not open in this browser.', null, ['Start again', startAgain])
        }
    }
}
function pos(e) {
    const r = c.getBoundingClientRect()
    return { x: (e.clientX - r.left) * c.width / r.width, y: (e.clientY - r.top) * c.height / r.height }
}
// The keyboard opens for a tap on a text field only: elsewhere, as on the reCAPTCHA's pictures, it
// would cover what the next tap is aimed at. It is decided here, during the tap, as phones require.
let fields = []
function onField(p) {
    return fields.some(([x, y, w, h]) => p.x >= x - 4 && p.x <= x + w + 4 && p.y >= y - 4 && p.y <= y + h + 4)
}
c.addEventListener('pointerup', (e) => {
    const p = pos(e)
    post({ t: 'tap', ...p })
    if (onField(p)) k.focus(); else k.blur()
})
// A tap also fires mouse events after pointerup: their mousedown would take the focus from the
// box that receives the keyboard, and typing would go nowhere.
c.addEventListener('mousedown', (e) => e.preventDefault())
c.addEventListener('wheel', (e) => { e.preventDefault(); post({ t: 'wheel', ...pos(e), dy: e.deltaY }) }, { passive: false })
let ty = null
c.addEventListener('touchstart', (e) => { ty = e.touches[0].clientY }, { passive: true })
c.addEventListener('touchmove', (e) => {
    const y = e.touches[0].clientY
    if (ty !== null && Math.abs(y - ty) > 10) { post({ t: 'wheel', ...pos(e.touches[0]), dy: ty - y }); ty = y }
}, { passive: true })
// Phone keyboards build a word before committing it: send it once it is committed.
let composing = false
function sendTyped() { if (!composing && k.value) { post({ t: 'text', text: k.value }); k.value = '' } }
k.addEventListener('compositionstart', () => { composing = true })
k.addEventListener('compositionend', () => { composing = false; sendTyped() })
k.addEventListener('input', sendTyped)
k.addEventListener('keydown', (e) => {
    if (['Backspace', 'Enter', 'Tab'].includes(e.key)) { e.preventDefault(); post({ t: 'key', key: e.key }) }
})
// Their Backspace and Enter often come without a key, only as an edit of the box.
k.addEventListener('beforeinput', (e) => {
    const key = { deleteContentBackward: 'Backspace', insertLineBreak: 'Enter', insertParagraph: 'Enter' }[e.inputType]
    if (key && !k.value) { e.preventDefault(); post({ t: 'key', key: key }) }
})
start()
</script></body></html>`;

function readJson(req, limit = 8192) {
    return new Promise((res, rej) => {
        let body = '';
        req.on('data', (d) => {
            body += d;
            if (body.length > limit) {
                req.destroy();
                rej(new Error('request too large'));
            }
        });
        req.on('error', rej);
        req.on('end', () => {
            try {
                res(JSON.parse(body));
            } catch (e) {
                rej(e);
            }
        });
    });
}

http.createServer(async (req, res) => {
    const url = new URL(req.url, 'http://x');
    const ip = addressOf(req);
    const found = sessions.get(url.searchParams.get('s') || '');
    // A session answers only to the browser that started it.
    const s = found && sameSecret(cookieOf(req, 'clk'), found.key) ? found : null;
    if (['/events', '/input'].includes(url.pathname) && !s) logDenied(ip, url.pathname, !!found);
    try {
        if (req.method === 'GET' && url.pathname === '/start') {
            res.writeHead(200, {
                'Content-Type': 'text/html', 'Cache-Control': 'no-store', 'Referrer-Policy': 'no-referrer',
                'X-Frame-Options': 'DENY', 'Content-Security-Policy':
                    "default-src 'self'; script-src 'unsafe-inline'; style-src 'unsafe-inline'; img-src data:",
            });
            return res.end(PAGE);
        }
        if (req.method === 'POST' && url.pathname === '/session') {
            const b = await readJson(req).catch(() => ({}));
            // The page explains each `error` to the visitor (PAGE).
            const refuse = (code, why, host) => {
                log('refused', host ? { ip, why, host } : { ip, why });
                res.writeHead(code, { 'Content-Type': 'application/json', 'Cache-Control': 'no-store' });
                return res.end(JSON.stringify({ error: why }));
            };
            if (!b || !validAuthUrl(b.auth)) return refuse(400, 'not-carelink');
            if (!validReturnUrl(b.return)) return refuse(400, 'return-not-local',
                hostOf(String(b.return)).replace(/[^A-Za-z0-9.:-]/g, '?').slice(0, 80));
            const visitor = visitorOf(ip);
            if (tooManyStarts(visitor)) return refuse(429, 'too-many');
            for (const other of sessions.values()) if (other.visitor === visitor) other.close('replaced');
            if (sessions.size >= MAX_SESSIONS) return refuse(503, 'busy');
            noteStart(visitor);
            const sess = new Session(b.auth, b.return, Number(b.w) || 400, Number(b.h) || 800, visitor, ip);
            sessions.set(sess.id, sess);
            try {
                await sess.start();
            } catch (e) {
                sess.close('could not start');
                throw e;
            }
            res.writeHead(200, {
                'Content-Type': 'application/json', 'Cache-Control': 'no-store',
                'Set-Cookie': `clk=${sess.key}; Path=/; HttpOnly; Secure; SameSite=Strict; Max-Age=900`,
            });
            return res.end(JSON.stringify({ id: sess.id }));
        }
        if (req.method === 'GET' && url.pathname === '/events' && s && !s.closed) {
            res.writeHead(200, { 'Content-Type': 'text/event-stream', 'Cache-Control': 'no-store' });
            s.clients.add(res);
            s.lastWatched = Date.now();
            if (s.lastFrame) res.write(`event: frame\ndata: ${s.lastFrame}\n\n`);
            if (s.fieldsJson) res.write(`event: fields\ndata: ${s.fieldsJson}\n\n`);
            req.on('close', () => s.clients.delete(res));
            return;
        }
        if (req.method === 'POST' && url.pathname === '/input' && s && !s.closed) {
            const ev = await readJson(req, 1024);
            if (!ev || typeof ev !== 'object') throw new Error('bad input');
            await s.input(ev);
            res.writeHead(204);
            return res.end();
        }
        res.writeHead(404);
        res.end();
    } catch (e) {
        log('error', { ip, path: url.pathname, message: e.message });
        if (!res.headersSent) res.writeHead(500);
        res.end();
    }
}).listen(PORT, HOST, () => log('listening', { url: `http://${HOST}:${PORT}/start` }));

// One failed request must not stop the sign-ins of others.
process.on('unhandledRejection', (e) => log('error', { message: e?.message || e }));

for (const sig of ['SIGINT', 'SIGTERM']) {
    process.on(sig, () => {
        for (const s of sessions.values()) s.close('shutdown');
        process.exit(0);
    });
}
