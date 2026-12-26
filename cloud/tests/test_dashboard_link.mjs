import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import vm from 'node:vm';
import { fileURLToPath } from 'node:url';
import { spawnSync } from 'node:child_process';

const html = readFileSync(new URL('../web/plant-dashboard/index.html', import.meta.url), 'utf8');
const asset = html.match(/src="assets\/(plants\.[0-9a-f]+\.js)"/)[1];
const source = readFileSync(new URL('../web/plant-dashboard/assets/' + asset, import.meta.url), 'utf8');
assert.equal(spawnSync(process.execPath, ['--check', fileURLToPath(new URL('../web/plant-dashboard/assets/' + asset, import.meta.url))]).status, 0);

const element = () => ({ value: '', dataset: {}, addEventListener() {}, classList: { toggle() {} } });
function load(query, fetch) {
  const nodes = new Map();
  const stored = new Map([['msv2.householdShareToken', 'household-A']]);
  const getElementById = key => {
    if (!nodes.has(key)) nodes.set(key, element());
    return nodes.get(key);
  };
  const context = vm.createContext({
    URL, URLSearchParams, console: { ...console, warn() {} },
    window: { location: { search: query, href: 'https://fixture.invalid/' + query }, addEventListener() {}, setInterval() {} },
    document: { getElementById, body: element(), cookie: '', addEventListener() {} },
    navigator: {},
    localStorage: { getItem: key => stored.get(key), setItem: (key, value) => stored.set(key, value), removeItem: key => stored.delete(key) },
    fetch,
  });
  vm.runInContext(source, context);
  return { context, stored, node: getElementById };
}

async function run(query, status, routeStatus = {}) {
  const calls = [];
  const page = load(query, async url => {
    const route = url.split('/').pop(), code = routeStatus[route] ?? status;
    calls.push(route);
    return { ok: code === 200, status: code, json: async () => code === 200
      ? { ok: true, snapshots: [], share: { share_token: 'household-B' } }
      : { ok: false, error: 'fixture failure' } };
  });
  for (let i = 0; i < 5; i++) await new Promise(resolve => setImmediate(resolve));
  return { ...page, calls };
}
const paired = await run('?rid=B&code=123&connect=1', 200);
assert.equal(paired.calls.join(), 'share-claim,share-snapshots');
assert.equal(paired.stored.get('msv2.householdShareToken'), 'household-B');
assert.equal(paired.node('connectPanel').hidden, true);
const down = await run('', 503);
assert.equal(down.stored.get('msv2.householdShareToken'), 'household-A');
assert.match(down.node('receivers').innerHTML, /Could not load the plants/);
assert.equal((await run('', 401)).stored.has('msv2.householdShareToken'), false);
// A scanned link that fails leaves a connected phone connected, and says why.
const refused = await run('?rid=B&code=123&connect=1', 200, { 'share-claim': 400 });
assert.equal(refused.stored.get('msv2.householdShareToken'), 'household-A');
assert.equal(refused.calls.join(), 'share-claim,share-snapshots');
assert.equal(refused.node('connectPanel').hidden, false);
assert.match(refused.node('connectNotice').textContent, /fixture failure/);
console.log('PASS household switching and transient refresh recovery');

// The page shows the cards in the display layout and nothing else, as the receiver's own screen
// does. Probes 4 and 7 were out of the layout but still transmitting, and showed as "Unassigned"
// (2026-12-14). With no layout at all, every probe heard is shown.
const { displayCards, readingsNow, drawStatus } = down.context;
const heard = [1, 4, 7, 10].map(sensor => ({ sensor, moisture: 100 + sensor }));
assert.equal(displayCards({ config: { cards: [{ sensor: 10 }, { sensor: 1 }, { sensor: 12 }] }, plants: heard }).map(card => card.sensor).join(), '10,1,12');
assert.equal(displayCards({ plants: heard }).map(card => card.sensor).join(), '1,4,7,10');
assert.equal(displayCards(undefined).length, 0);
console.log('PASS page shows only the display layout');

// The receiver's card code decides what a card says; the snapshot's age decides whether it may still say it.
const now = Date.parse('2026-12-25T12:00:00Z');
const row = (minutes, extra = {}) => ({
  received_at: new Date(now - minutes * 60000).toISOString(),
  snapshot: { plants: [{ sensor: 3, moisture: -5, moistureScale: 4, ageMs: 60000, moistureAgeMs: 60000,
    autoCal: { ready: true, region: true, dryBound: 0, wetBound: 100, waterLeftLine: 10 }, ...extra }] },
});
function draw(snapshotRow, silent = false) {
  const parts = { statusGrid: element(), statusSummary: element() };
  drawStatus({ cards: [{ sensor: 3, plant: 'Fern', moisture: { auto: true } }] }, readingsNow(snapshotRow, now), id => parts[id], silent);
  return { grid: parts.statusGrid.innerHTML, summary: parts.statusSummary.innerHTML };
}
assert.match(draw(row(5)).summary, /^Water now: Fern/);
assert.match(draw(row(5)).grid, /6 min ago/);
assert.match(draw(row(63)).summary, /^Water now: Fern/);
for (const old of [draw(row(65)), draw(row(5, { moistureAgeMs: 3700000 })), draw(row(5, { moistureStale: true }))]) {
  assert.doesNotMatch(old.summary, /Water now/);
  assert.match(old.grid, /No reading/);
}
assert.match(draw(row(65)).grid, /out of range/);
assert.doesNotMatch(draw(row(65), true).grid, /out of range/);   // the receiver is silent, not the probe
assert.match(draw(row(5, { autoCal: undefined })).grid, /Updating/);
assert.match(draw(row(5, { autoCal: { ready: false } })).grid, /Learning/);
console.log('PASS cards age with the snapshot');
