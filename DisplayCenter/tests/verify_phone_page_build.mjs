// The receiver's two phone page headers match DisplayCenter/ui/phone_page, so the other checks here read the page that gets
// flashed. Then build_phone_page.py on a copy: it rebuilds what is missing or old, and never writes over an edit made by hand.
//   Run: node DisplayCenter/tests/verify_phone_page_build.mjs
import assert from "node:assert/strict";
import { spawnSync } from "node:child_process";
import { appendFileSync, cpSync, mkdtempSync, readFileSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const displayCenter = join(dirname(fileURLToPath(import.meta.url)), "..");
const SCRIPT = "scripts/build_phone_page.py", SKETCH = "arduino/Treebeard_ESP32_Display_Runtime";
const PAGE = `${SKETCH}/MobileAppPage.h`, GZIP = `${SKETCH}/MobileAppPageGz.h`;
const build = (root, ...args) => {
  const run = spawnSync(process.env.PYTHON || "python", [join(root, SCRIPT), ...args], { encoding: "utf8" });
  if (run.error) throw run.error;
  return { code: run.status, text: run.stdout + run.stderr };
};

const now = build(displayCenter, "--check");
assert.equal(now.code, 0, now.text);

const copy = mkdtempSync(join(tmpdir(), "phone-page-"));
try {
  for (const path of [SCRIPT, "ui/phone_page", PAGE, GZIP]) cpSync(join(displayCenter, path), join(copy, path), { recursive: true });
  const read = (path) => readFileSync(join(copy, path), "utf8");
  const page = read(PAGE), gzip = read(GZIP);
  const rebuilt = (what) => {
    const run = build(copy);
    assert.equal(run.code, 0, `${what}: ${run.text}`);
    assert.ok(read(PAGE) === page && read(GZIP) === gzip, `${what}: not the same two headers again`);
  };

  rmSync(join(copy, GZIP));
  rebuilt("compressed copy missing");
  rmSync(join(copy, PAGE));
  rebuilt("page missing");
  rmSync(join(copy, PAGE));
  rmSync(join(copy, GZIP));
  rebuilt("both missing");

  // An edit to the source reaches both headers.
  const source = "ui/phone_page/scripts/status.js", before = read(source);
  appendFileSync(join(copy, source), "// changed\n");
  assert.equal(build(copy, "--check").code, 1, "--check must notice a changed source file");
  assert.equal(build(copy).code, 0);
  assert.ok(read(PAGE).includes("// changed") && read(GZIP) !== gzip);

  // With the compressed copy gone there is nothing to tell an old page from an edited one: keep it, and say so.
  writeFileSync(join(copy, source), before);
  rmSync(join(copy, GZIP));
  const unsure = build(copy);
  assert.equal(unsure.code, 1);
  assert.match(unsure.text, /MobileAppPageGz\.h is missing/);
  assert.doesNotMatch(unsure.text, /MobileAppPage\.h was edited by hand/);
  assert.ok(read(PAGE).includes("// changed"));

  writeFileSync(join(copy, PAGE), page.replace("</body>", "<!-- by hand --></body>"));
  writeFileSync(join(copy, GZIP), gzip);
  const edited = build(copy);
  assert.equal(edited.code, 1);
  assert.match(edited.text, /MobileAppPage\.h was edited by hand/);
  assert.ok(read(PAGE).includes("by hand"), "the edit must still be there");
} finally {
  rmSync(copy, { recursive: true, force: true });
}
console.log("PASS phone page headers: up to date, rebuilt when missing or old, and a hand edit is kept");
