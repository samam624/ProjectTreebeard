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

// Exercise the hosted build with both reminder modes. Plant advice must never draw a moisture target.
const [demo] = down.context.demoSnapshots();
for (const name of ['Alocasia', 'Rex begonia']) {
  const card = displayCards(demo.snapshot).find(card => card.plantType === name);
  assert.ok(card, name + ' has a demo card');
  const parts = { statusGrid: element(), statusSummary: element() };
  drawStatus({ cards: [card] }, readingsNow(demo, Date.now()), id => parts[id], false);
  const html = parts.statusGrid.innerHTML;
  assert.doesNotMatch(html, /guide-range|full soak|% left\. |\(now /);
  if (name === 'Rex begonia') {
    assert.match(html, /until watering/);
    assert.doesNotMatch(html, /now 71%/);
    assert.doesNotMatch(html, /guide-range|water-line/);
    assert.match(html, /Check after 5\u20137 days/);
  } else {
    assert.match(html, /Growing guides say/);
    assert.doesNotMatch(html, /Check after/);
  }
}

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

// Receivers from 2026-12-25 on send their verdict and water left. The page takes those as they are: neither the reading
// nor the range beside them can change the advice. The older receivers above send only the range.
const answer = (verdict, waterLeft, extra = {}) => draw(row(5, { moisture: 9000,
  autoCal: { ready: true, region: true, verdict, waterLeft, dryBound: 0, wetBound: 9000, waterLeftLine: 10, ...extra } }));
assert.match(answer('ok', 62).grid, /<strong class="">62%<\/strong><span>water left<\/span>/);
assert.match(answer('ok', 62, { dryBound: 9500, wetBound: 9600 }).summary, /Nothing needs water/);
assert.match(answer('water now', 6).summary, /^Water now: Fern/);
assert.match(answer('water now', 6).grid, /Water now<\/strong><span>6% left/);
assert.match(answer('water now', 6).grid, /class="fill warn" style="width:6\.0%"/);
assert.match(answer('overdue', 0).grid, /0% left[\s\S]*class="fill danger" style="width:0\.0%"/);
assert.doesNotMatch(answer('ok', undefined).grid, /9000/);   // a days timer just after a restart
assert.match(answer('ok', undefined).summary, /Nothing needs water/);
assert.match(draw(row(65, { autoCal: { ready: true, region: true, verdict: 'overdue', waterLeft: 0 } })).grid, /No reading/);
assert.match(draw(row(5)).grid, /Water now<\/strong><\/div>/);   // an older receiver: the advice, with no number
console.log('PASS the receiver\'s own verdict and water left are shown as sent');
