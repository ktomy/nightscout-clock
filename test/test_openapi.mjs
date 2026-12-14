// Tests that the OpenAPI spec matches the device API contract.

import assert from "node:assert/strict";
import fs from "node:fs";
import path from "node:path";
import test from "node:test";
import { fileURLToPath } from "node:url";

const ROOT = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const read = (file) => fs.readFileSync(path.join(ROOT, file), "utf8");

const spec = read("openapi.yaml");

test("openapi.yaml excludes simulated button routes", () => {
  assert.doesNotMatch(spec, /^  \/api\/button\//m);
});

test("openapi.yaml documents GET /api/wifi/scan", () => {
  const wifiScan = spec.split("  /api/wifi/scan:\n")[1]?.split(/\n  \//, 1)[0];
  assert.ok(wifiScan, "GET /api/wifi/scan should be defined");
  assert.match(wifiScan, /^    get:/);
  assert.match(wifiScan, /'200':[\s\S]*?ssid:[\s\S]*?rssi:[\s\S]*?open:/);
  assert.match(wifiScan, /'202':[\s\S]*?status: scanning/);
  assert.match(wifiScan, /'401':[\s\S]*?components\/responses\/Unauthorized/);
  assert.match(wifiScan, /'503':[\s\S]*?error: scan failed/);
});

test("openapi.yaml defines POST /api/face", () => {
  assert.ok(spec.includes("  /api/face:"));
  assert.ok(spec.includes("    post:"));
});

test("openapi.yaml defines GET /api/faces with each face's active state", () => {
  assert.match(spec, /  \/api\/faces:\n    get:/);
  const faces = spec.split("  /api/faces:\n")[1]?.split(/\n  \//, 1)[0];
  assert.match(faces, /required: \[id, name, active\]/);
});

test("openapi.yaml has one definition for each face route", () => {
  for (const route of [
    "/api/face",
    "/api/faces",
    "/api/face/next",
    "/api/face/prev",
  ]) {
    const definitions =
      spec.match(new RegExp(`^  ${route.replaceAll("/", "\\/")}:$`, "gm")) ||
      [];
    assert.equal(definitions.length, 1, `${route} should be defined once`);
  }
  assert.doesNotMatch(spec, /^  \/api\/face\/:$/m);
  assert.doesNotMatch(spec, /^  \/api\/faces\/:$/m);
});

test("openapi.yaml defines POST /api/face/next", () => {
  assert.ok(spec.includes("  /api/face/next:"));
  assert.ok(spec.includes("    post:"));
});

test("openapi.yaml defines POST /api/face/prev", () => {
  assert.ok(spec.includes("  /api/face/prev:"));
  assert.ok(spec.includes("    post:"));
});

test("display mutation routes document setup-mode unavailability", () => {
  const unavailableResponses =
    spec.match(/'503':\n\s+\$ref: '#\/components\/responses\/DisplayControlUnavailable'/g) || [];
  assert.equal(unavailableResponses.length, 6);
});

test("openapi.yaml defines POST /api/brightness/next", () => {
  assert.match(spec, /  \/api\/brightness\/next:\n    post:/);
});

test("openapi.yaml defines POST /api/brightness/prev", () => {
  assert.match(spec, /  \/api\/brightness\/prev:\n    post:/);
});

test("openapi.yaml names the brightness values of the middle button's cycle", () => {
  const percents = Array.from({ length: 10 }, (_, i) => `'${(i + 1) * 10}'`);
  const values = ["'off'", "'red'", "'min'", ...percents, "'auto_linear'", "'auto_dimmed'"];
  assert.ok(spec.includes(`enum: [${values.join(", ")}]`));
  const brightness = spec.split("  /api/brightness:\n")[1]?.split(/\n  \//, 1)[0];
  assert.ok(brightness, "/api/brightness should be defined");
  assert.equal(brightness.match(/\$ref: '#\/components\/schemas\/BrightnessValue'/g)?.length, 2);
});

// Routes the firmware registers that are not part of the API: the settings page and its files, and
// the probes phones and computers send to detect a captive portal.
const NOT_DOCUMENTED = new Set([
  "/", "/index.html", "/clockemu.js", "/favicon.ico", "/hotspot-detect.html", "/generate_204",
  "/connecttest.txt",
]);

test("openapi.yaml documents every route the firmware registers, and no other", () => {
  const routes = new Set();
  // The platforms serve the routes but register none.
  const sources = fs.readdirSync(path.join(ROOT, "src"), { recursive: true })
    .filter((f) => f.endsWith(".cpp") && !f.startsWith("platform"));
  for (const file of sources) {
    // A path passed to a call, as route registrations do; the paths of outgoing requests are
    // concatenated instead.
    for (const [, route] of read(`src/${file}`).matchAll(/"(\/[\w./-]*)"\s*[,)]/g)) {
      if (!NOT_DOCUMENTED.has(route)) routes.add(route);
    }
  }
  const documented = new Set([...spec.matchAll(/^  (\/[^:\s]*):$/gm)].map((m) => m[1]));
  assert.deepEqual([...documented].sort(), [...routes].sort());
});
