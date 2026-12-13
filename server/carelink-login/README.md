# CareLink sign-in helper

Medtronic CareLink signs in through Auth0 with a Google reCAPTCHA, and its sign-in ends at the
CareLink Connect app's own address, `com.medtronic.carepartner:/sso?code=...`. The clock can show
neither, and an ordinary browser drops that address without showing it. This helper runs Chrome on
a server and streams it to the visitor's browser: the person signs in on CareLink's real page,
reCAPTCHA and two-factor code included, from a phone, and the helper sends the end of the sign-in
back to their clock.

It is not part of the firmware, and the clock does not need it to run: once signed in, the clock
renews its sign-in by itself (`src/sources/BGSourceMedtronic.cpp`).

## How a sign-in goes

1. The clock's settings page asks the clock for a sign-in address (`POST /api/carelink/signin`).
   The clock makes a PKCE verifier and keeps it; the address carries only its challenge.
2. The page opens `https://<helper>/start?auth=<that address>&return=http://<clock>/api/carelink/callback`.
3. The helper starts a Chrome with an empty profile, opens the address in it, and streams the
   screen as JPEG frames (server-sent events). Taps, scrolling and typing go back to Chrome.
4. When CareLink redirects to `com.medtronic.carepartner:/sso?code=...&state=...`, the helper
   catches the redirect, sends the visitor's browser to the return address with `code` and
   `state`, and closes the Chrome and deletes its profile.
5. The clock checks the state, exchanges the code with its verifier, and keeps the refresh token.

The helper never sees a token: a code is useless without the clock's verifier. It does see what the
visitor types into CareLink's page, the password included, the way any remote browser does. It keeps
nothing and logs no addresses.

## What it refuses

- A sign-in address that is not CareLink's (`carelink-login.minimed.eu` or `.com`, `/authorize`,
  the app's redirect address, an S256 PKCE challenge).
- A return address that is not `/api/carelink/callback` on the visitor's own network: a private IPv4
  address, a name without dots, or a name ending in `.local`, `.lan`, `.home`, `.home.arpa`,
  `.internal`, `.localdomain` or `.fritz.box`, which home routers use and public DNS never has. Otherwise a link made by someone else could send
  a person's sign-in to them.
- Pages outside the sign-in: the streamed tab opens only `minimed.eu` and `minimed.com` pages, and
  frames in it also the reCAPTCHA's (`/recaptcha/` on `www.recaptcha.net` or `www.google.com`).
  Any other window, such as one a link opens, is closed at once.
- Any other address, for the whole browser: Chrome sends everything but the hosts the sign-in loads
  from (`PROXY_BYPASS`) to a proxy that does not exist, so no page, frame or script reaches another
  site, the server's own services or its network. If CareLink starts loading from a new host, add it
  there.
- Watching or driving a session from any browser but the one that started it: the session's secret
  is in that browser's cookie, so a link to someone else's session shows nothing and cannot take
  their sign-in.
- More than one session per visitor address (a new one replaces the old), more than `MAX_SESSIONS`
  at once, and sessions older than 10 minutes. `nginx.conf` also limits how often a visitor starts
  one and sends input.

Chrome is driven over a pipe (`--remote-debugging-pipe`), not a port, runs with its own sandbox as
an unprivileged user, and downloads are refused.

## Timeouts and limits

A sign-in's Chrome is killed, with all its processes, and its profile deleted when the sign-in ends:
10 minutes after it started, after 4 minutes without input, a minute after nobody watches it, when the
same visitor starts another, or 2 seconds after it caught the code. At most `MAX_SESSIONS` run at
once. A visitor, an IPv4 address or an IPv6 /64, may start 12 an hour, and nginx allows 6 a minute.

## Errors the visitor sees

The page explains each refusal and offers to try again; where retrying may not help, it asks to open
a GitHub issue quoting `I got error <code> at <time> UTC`, which matches the journal (`refused`, `end`):

| Code | Cause |
| --- | --- |
| `E503-busy` | `MAX_SESSIONS` sign-ins running; the page retries every 15 seconds by itself. |
| `E429-too-many` | 12 sign-ins this hour from the visitor. A bare `429` is nginx's limit of 6 a minute, shown without a code. |
| `E400-not-carelink`, `E400-return-not-local` | The link did not come from a clock's settings page, or the clock is not on a home network. For `return-not-local` the page also suggests opening the clock's settings page by its IP address, in case its name is one the helper does not recognize. |
| `E-ended-<why>` | The browser stopped unexpectedly, such as `chrome-exited`. |
| `E-network`, `E502`, other `E<status>` | The helper could not be reached or failed. |

## Logs

One line per event in the journal, `event key=value ...`, with the visitor's address but never the
sign-in address, the code, cookies or anything typed:

| Event | Meaning |
| --- | --- |
| `start` | A sign-in started: `s` (its first 6 characters), `ip`, `region`, `sessions` running. |
| `signed-in` | CareLink gave a code and the visitor was sent back to the clock, `after` how long. The clock then finishes the sign-in. |
| `end` | It ended, `why`: `done`, `timeout`, `idle`, `left`, `replaced`, `chrome exited`, `could not start`. |
| `refused` | No sign-in started, `why`: `not-carelink` (not a clock's CareLink link), `return-not-local`, `too-many` (12 an hour), `busy`. |
| `denied` | Someone asked for a session without its cookie, someone else's link or a guess; once a minute per address with a `count`. |
| `blocked`, `window-closed` | The streamed browser tried to open a page that is not allowed (host only). |
| `error` | A request failed. |

```sh
journalctl -u carelink-login --since -7d -o cat | awk '{print $1}' | sort | uniq -c   # events by kind
journalctl -u carelink-login --since -7d | grep -E ' (signed-in|refused|denied|blocked|window-closed) '
sudo awk '$1 ~ /^carelink\.nsromania\.info/ && $10 == 429 {print $2}' /var/log/nginx/access.log | sort | uniq -c   # rate limited
```

## Running it

It needs Node.js 22 or later and Google Chrome or Chromium, and no npm packages. Keep Chrome
updated: on the server, unattended-upgrades installs Google's Chrome updates
(`/etc/apt/apt.conf.d/52unattended-upgrades-google-chrome`).

```sh
PORT=8790 HOST=127.0.0.1 CHROME=/usr/bin/google-chrome TRUST_PROXY=1 node carelink-login.mjs
```

| Variable | Default | Meaning |
|---|---|---|
| `PORT`, `HOST` | `8790`, `127.0.0.1` | Where it listens. |
| `CHROME` | `/usr/bin/google-chrome` | The browser. |
| `CHROME_FLAGS` | empty | Extra flags, such as `--no-sandbox` where Chrome must run as root. |
| `MAX_SESSIONS` | `3` | Browsers at once, a Chrome each. |
| `TRUST_PROXY` | off | `1` to take the visitor's address from `X-Forwarded-For`. |

Put it behind a reverse proxy with HTTPS: people type their CareLink password into the streamed page.
The proxy must not buffer the event stream (`/events`), and must pass in `X-Forwarded-For` only the address it saw, not one the client sent: see `nginx.conf`.

It runs at `https://carelink.nsromania.info`: on the server, files in `/opt/carelink-login`, the unit as `carelink-login.service`, and `nginx.conf` here as `/etc/nginx/sites-available/carelink.nsromania.info`. To update it, back up and copy `carelink-login.mjs` to `/opt/carelink-login/`, then `systemctl restart carelink-login`; this ends sign-ins in progress.

`carelink-login.service` is its systemd unit; set the Node path in `ExecStart`. On Ubuntu 24.04, Google Chrome's package brings the AppArmor profile its sandbox needs, so no `--no-sandbox`. The settings page names the helper in
`CARELINK_SIGN_IN_HELPER` (`web/src/js/schema.js`).

## What to expect

- CareLink decides per sign-in what it asks: sometimes only the reCAPTCHA box, sometimes a picture
  challenge, sometimes a two-factor code. All of them work in the stream.
- A care-partner account has one live sign-in: signing in on the clock ends the sign-in elsewhere,
  and the other way round. The clock learns it at its next renewal, up to 3 hours later, and asks for
  a new sign-in. A patient's own account has been seen to keep working next to the patient's phone.
- Without the helper, a person with a computer can sign in in their own browser: the settings page
  opens the CareLink address, and takes the `com.medtronic.carepartner:/sso?...` address pasted from
  the developer tools' Network tab.
