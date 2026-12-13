#!/usr/bin/env python3
"""Render the current configuration UI with sample data, without a clock or server."""

import argparse
import gzip
import json
import mimetypes
from pathlib import Path
import subprocess
import sys
from urllib.parse import unquote, urlsplit


ROOT = Path(__file__).resolve().parents[1]
ORIGIN = "http://nsclock.test"
# The builds the firmware card reads from nsclock.app, answered here with the clock's own version.
MANIFEST_URLS = {
    "https://nsclock.app/manifest.json": "",
    "https://nsclock.app/debug/manifest-debug.json": "-debug",
    "https://nsclock.app/tc002/manifest.json": "",
    "https://nsclock.app/tc002/manifest-debug.json": "-debug",
}


def positive_int(value):
    number = int(value)
    if number <= 0:
        raise argparse.ArgumentTypeError("must be greater than zero")
    return number


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--output", type=Path, default=ROOT / "docs/images/web-ui.png",
        help="PNG destination (default: docs/images/web-ui.png in the repository)",
    )
    parser.add_argument("--width", type=positive_int, default=1440, help="viewport width (default: 1440)")
    parser.add_argument("--height", type=positive_int, default=900, help="viewport height (default: 900)")
    parser.add_argument("--browser", type=Path, help="use an installed Chrome/Chromium executable")
    parser.add_argument(
        "--all-tabs", action="store_true",
        help="capture every tab; append the tab ID to --output for tabs other than Display",
    )
    parser.add_argument(
        "--clock", choices=["tc001", "tc002"], default="tc001", help="the clock whose page to show",
    )
    args = parser.parse_args()
    if args.output.suffix.lower() != ".png":
        parser.error("--output must have a .png extension")

    try:
        from playwright.sync_api import Error, sync_playwright
    except ImportError:
        parser.exit(1, "Install dependencies: python -m pip install playwright\n"
                    "Then install Chromium: python -m playwright install chromium\n")

    try:
        subprocess.run(["node", str(ROOT / "web/emulator/build.mjs"), "--clock", args.clock], cwd=ROOT, check=True)
        subprocess.run(["node", str(ROOT / "web/build.mjs"), "--clock", args.clock], cwd=ROOT, check=True)
    except FileNotFoundError:
        parser.exit(1, "Install Node.js using the version in .node-version.\n")
    except subprocess.CalledProcessError:
        parser.exit(1, "Web asset generation failed; screenshot cancelled.\n")

    # Always start from factory defaults, never a developer's private config.json.
    config = json.loads((ROOT / "data/config_initial.json").read_text())
    own_config = ROOT / f"data/config_{args.clock}.json"
    if own_config.is_file():
        config.update(json.loads(own_config.read_text()))
    config.update({
        "ssid": "Home WiFi",
        "password": "example-password",
        "data_source": "nightscout",
        "nightscout_url": "https://example.com",
        "units": "mgdl",
        "tz": "Europe/Amsterdam",
        "tz_libc": "CET-1CEST,M3.5.0,M10.5.0/3",
    })
    version = (ROOT / "data/version.txt").read_text().strip()
    errors = []

    def serve(route):
        url = urlsplit(route.request.url)
        path = unquote(url.path)
        if route.request.method != "GET":
            errors.append(f"Unexpected request: {route.request.method} {path}")
            route.abort()
        elif route.request.url.split("?", 1)[0] in MANIFEST_URLS:
            suffix = MANIFEST_URLS[route.request.url.split("?", 1)[0]]
            route.fulfill(json={
                "version": version + suffix,
                "builds": [{"parts": [{"path": "artifacts/firmware.bin", "offset": 65536 if args.clock == "tc001" else 0}]}],
            })
        elif f"{url.scheme}://{url.netloc}" != ORIGIN:
            errors.append(f"Unexpected external request: {route.request.url}")
            route.abort()
        elif path == "/config.json":
            route.fulfill(json=config)
        elif path == "/api/auth/status":
            route.fulfill(json={"enabled": False, "authenticated": False})
        elif path == "/api/status":
            route.fulfill(json={
                "isInAPMode": False, "isConnected": True, "hasInternet": True, "rssi": -65,
                "bgSourceStatus": "connected", "sgv": 110,
                "hasRecentData": True, "faceId": "big_text", "debug": False,
            })
        elif path == "/api/update/previous":
            route.fulfill(json={"available": False})
        elif path == "/version.txt":
            route.fulfill(content_type="text/plain", body=version)
        else:
            name = path.lstrip("/") or "index.html"
            asset = (ROOT / "data" / name).resolve()
            own_asset = (ROOT / "data" / args.clock / name).resolve()
            if own_asset.with_name(own_asset.name + ".gz").is_file():
                asset = own_asset
            if not asset.is_relative_to(ROOT / "data"):
                errors.append(f"Invalid asset path: {path}")
                route.abort()
                return
            compressed = asset.with_name(asset.name + ".gz")
            if compressed.is_file():
                body = gzip.decompress(compressed.read_bytes())
            elif asset.is_file():
                body = asset.read_bytes()
            else:
                errors.append(f"Missing UI asset: {path}")
                route.fulfill(status=404, body="Not found")
                return
            content_type = mimetypes.guess_type(asset.name)[0] or "application/octet-stream"
            route.fulfill(content_type=content_type, body=body)

    try:
        with sync_playwright() as playwright:
            options = {"headless": True}
            if args.browser:
                options["executable_path"] = str(args.browser.resolve())
            browser = playwright.chromium.launch(**options)
            context = browser.new_context(
                viewport={"width": args.width, "height": args.height},
                device_scale_factor=1, locale="en-US", timezone_id="Europe/Amsterdam",
                color_scheme="dark", reduced_motion="reduce", service_workers="block",
            )
            context.route("**/*", serve)
            page = context.new_page()
            page.on("pageerror", lambda error: errors.append(str(error)))
            page.goto(ORIGIN, wait_until="load")
            page.locator("body[data-state=ready]").wait_for(state="attached")
            page.wait_for_function("document.querySelector('#pill_wifi b').textContent === 'Good'")
            page.wait_for_function(
                "document.querySelector('#fw_body').textContent.includes('Switch to the debug build')"
            )
            page.evaluate("document.fonts.ready")
            # The face pictures are drawn one per frame after load; wait until every visible one has pixels.
            page.wait_for_function("""() => [...document.querySelectorAll('#card_faces canvas')]
                .filter(c => !c.hidden && c.offsetParent)
                .every(c => c.getContext('2d').getImageData(0, 0, c.width, c.height).data.some(v => v))""",
                timeout=15000)
            if errors:
                raise RuntimeError("UI failed to render cleanly:\n" + "\n".join(errors))
            args.output.parent.mkdir(parents=True, exist_ok=True)
            tabs = page.locator(".tabs [data-tab]").evaluate_all(
                "buttons => buttons.map(button => button.dataset.tab)"
            ) if args.all_tabs else ["display"]
            for tab in tabs:
                page.set_viewport_size({"width": args.width, "height": args.height})
                # Desktop and phone navigation share tab IDs; click the visible control.
                page.locator(f'[data-tab="{tab}"]:visible').click()
                page.locator(f"#tab_{tab}").wait_for(state="visible")
                # Put fixed controls at the bottom of the full-page image, not over its fields.
                page.set_viewport_size({
                    "width": args.width,
                    "height": page.evaluate("document.documentElement.scrollHeight"),
                })
                output = args.output if tab == "display" else args.output.with_name(
                    f"{args.output.stem}-{tab}{args.output.suffix}"
                )
                page.screenshot(path=str(output), full_page=True, animations="disabled")
                print(f"Saved {output.resolve()}")
            if errors:
                raise RuntimeError("UI failed to render cleanly:\n" + "\n".join(errors))
            browser.close()
    except (Error, RuntimeError, OSError) as error:
        print(f"Screenshot failed: {error}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
