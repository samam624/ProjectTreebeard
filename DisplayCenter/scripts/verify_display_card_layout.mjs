import fs from "node:fs";
import path from "node:path";
import { fileURLToPath } from "node:url";

const repoRoot = path.resolve(path.dirname(fileURLToPath(import.meta.url)), "..");
const firmwarePath = path.join(
  repoRoot,
  "arduino",
  "Treebeard_ESP32_Display_Runtime",
  "Treebeard_ESP32_Display_Runtime.ino",
);
const source = fs.readFileSync(firmwarePath, "utf8");

function check(condition, message) {
  if (!condition) throw new Error(message);
}

check(source.includes("formatBatteryPercent(batteryPct, out, outSize);"), "compact battery header formatter is missing");
check(!source.includes('snprintf(out, outSize, "Batt: %s", percent);'), 'legacy "Batt:" header label is still present');
check(source.includes("const int CARD_INFO_COLUMN_WIDTH = 24;"), "compact battery/temperature column width is missing");
check(!/drawBar\([^\n]*batteryPct/.test(source), "a battery progress bar is still rendered");
check(!/drawTextLeft\("Moist"/.test(source), 'legacy "Moist" label is still rendered');
check(source.match(/drawTextLeft\("Moisture"/g)?.length >= 4, 'the full "Moisture" label is not used in every card path');
check(source.includes("max(24, h - 57)"), "expanded art-region geometry is missing");

function gridForCardCount(count) {
  if (count === 1) return [1, 1];
  if (count === 2) return [2, 1];
  if (count === 3) return [3, 1];
  if (count === 4) return [2, 2];
  if (count <= 6) return [3, 2];
  if (count <= 8) return [4, 2];
  if (count === 9) return [3, 3];
  if (count <= 12) return [4, 3];
  return [4, 4];
}

const rangeMarkRows = Number(source.match(/const int MOISTURE_RANGE_MARK_ROWS = (\d+);/)?.[1]);
check(rangeMarkRows > 0, "the water-now range mark height is missing");
check(
  source.match(/const int moistRowBottom = y \+ h - 6 \+ MOISTURE_RANGE_MARK_ROWS;/g)?.length === 2,
  "both value-changed clears must reach down over the water-now range mark",
);

// Tapped card, size-2 rows (drawDetailLargeRows): one and two plants must use them, three or more
// must not, and the widest values each row can hold must fit beside its label.
const largeRows = Number(source.match(/const uint8_t DETAIL_LARGE_ROWS = (\d+);/)?.[1]);
const largeRowMin = Number(source.match(/const int DETAIL_LARGE_ROW_MIN = (\d+);/)?.[1]);
check(largeRows > 0 && largeRowMin >= 18, "the size-2 detail row constants are missing");
check(
  source.match(/if \(detailLargeColumns\(w, infoH\) > 0\)/g)?.length === 2,
  "the full and the data-only detail paints must choose the size-2 rows by the same test",
);
const [largeTwoColumnWidth, largeOneColumnWidth] = ["return 2;", "? 1 : 0;"].map((end) => {
  const body = source.slice(source.indexOf("uint8_t detailLargeColumns(int w, int infoH)\n{"));
  return Number([...body.slice(0, body.indexOf(end)).matchAll(/w >= (\d+)/g)].at(-1)?.[1]);
});
const widestDetailRows = [
  ["Received", "9999999"], ["Wake", "4294967295"], ["Raw", "79000.0 ohm"], ["Charging", "Yes"], ["Measured", ">999h"],
];

const panelWidth = 480;
const panelHeight = 320;
const padding = 6;
const gap = 6;
const top = 34;
for (let count = 1; count <= 16; count += 1) {
  const [columns, rows] = gridForCardCount(count);
  const cardWidth = Math.trunc((panelWidth - padding * 2 - gap * (columns - 1)) / columns);
  const cardHeight = Math.trunc((panelHeight - top - padding - gap * (rows - 1)) / rows);
  const compact = cardHeight < 76;
  const inset = compact ? 5 : 7;
  const innerWidth = cardWidth - inset * 2;
  check(innerWidth >= 24, `${count} cards: 100% does not fit the compact header column`);

  if (compact) {
    let moistureY = Math.max(18, cardHeight - 25);
    let barY = moistureY + 13;
    if (barY + 5 > cardHeight - 4) {
      const shift = barY + 5 - (cardHeight - 4);
      moistureY -= shift;
      barY -= shift;
    }
    moistureY = Math.max(17, moistureY);
    barY = Math.max(moistureY + 11, barY);
    check(moistureY >= 17, `${count} cards: compact moisture label overlaps the header`);
    check(barY + 5 <= cardHeight - 4, `${count} cards: compact moisture bar leaves the card`);
    continue;
  }

  const artTop = 24;
  const artHeight = Math.max(24, cardHeight - 57);
  const largeColumns = cardWidth >= largeTwoColumnWidth && artHeight >= (largeRows / 2) * largeRowMin ? 2
    : cardWidth >= largeOneColumnWidth && artHeight >= largeRows * largeRowMin ? 1 : 0;
  check(largeColumns === (count === 1 ? 2 : count === 2 ? 1 : 0), `${count} cards: wrong text size for the tapped card`);
  if (largeColumns > 0) {
    const rowWidth = largeColumns === 2 ? Math.trunc((cardWidth - 14) / 2) - 6 : cardWidth - 14;
    for (const [label, value] of widestDetailRows) {
      check((label.length + value.length) * 12 + 6 <= rowWidth, `${count} cards: "${label}" and "${value}" collide on the tapped card`);
    }
  }
  const artBottom = artTop + artHeight;
  const moistureLabelY = cardHeight - 29;
  const moistureBarY = cardHeight - 14;
  check(artBottom <= moistureLabelY - 4, `${count} cards: sprite and moisture label overlap`);
  check(moistureBarY + 8 <= cardHeight - 6, `${count} cards: moisture bar leaves the card`);
  check(moistureBarY + 8 + rangeMarkRows <= cardHeight - 2, `${count} cards: the water-now range mark reaches the card border`);
  check(innerWidth >= 82, `${count} cards: Moisture plus a five-digit value cannot fit`);
}

console.log("Display card layout contract OK for 1-16 cards on the 480x320 panel.");
