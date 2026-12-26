#pragma once
#include <Arduino.h>

const char TREEBEARD_MOBILE_APP_HTML[] PROGMEM = R"rawliteral(
<!doctype html>
<html lang="en">
<head>
  <meta charset="utf-8">
  <meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover">
  <meta name="theme-color" content="#0e141b">
  <meta name="mobile-web-app-capable" content="yes">
  <meta name="apple-mobile-web-app-capable" content="yes">
  <meta name="apple-mobile-web-app-title" content="Display Center">
  <link rel="manifest" href="/manifest.webmanifest">
  <link rel="icon" href="/app-icon.svg" type="image/svg+xml">
  <link rel="apple-touch-icon" href="/app-icon.svg">
  <title>Display Center</title>
  <style>
    :root {
      color-scheme: dark;
      --bg: #0e141b;
      --panel: #17212b;
      --panel-2: #1f2c38;
      --well: #0a1015;
      --text: #f5f7fa;
      --muted: #9bafb9;
      --accent: #20c997;
      --warn: #ffb020;
      --danger: #ff6b70;
      --line: rgba(255,255,255,.1);
      --radius: 12px;
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      min-height: 100vh;
      background: var(--bg);
      color: var(--text);
      font: 15px/1.45 system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
      -webkit-text-size-adjust: 100%;
    }
    h1, h2, p { margin: 0; }
    [hidden], .hidden { display: none !important; }
    :focus-visible { outline: 2px solid var(--accent); outline-offset: 2px; }

    /* ---- Page frame ---- */
    header {
      position: sticky;
      top: 0;
      z-index: 5;
      background: rgba(14,20,27,.94);
      border-bottom: 1px solid var(--line);
      padding: max(12px, env(safe-area-inset-top)) 14px 0;
      backdrop-filter: blur(12px);
    }
    .head-row, .tabs { max-width: 960px; margin-inline: auto; }
    main { max-width: 988px; margin-inline: auto; }   /* 960px plus its own side padding */
    .head-row { display: flex; align-items: baseline; justify-content: space-between; gap: 12px; }
    h1 { font-size: 20px; line-height: 1.25; overflow: hidden; text-overflow: ellipsis; white-space: nowrap; }
    .live { flex: none; color: var(--muted); font-size: 13px; }
    .live::before { content: ""; display: inline-block; width: 8px; height: 8px; margin-right: 6px; border-radius: 50%; background: var(--muted); }
    .live.on::before { background: var(--accent); }
    .live.lost { color: var(--warn); }
    .live.lost::before { background: var(--warn); }
    .tabs { display: flex; margin-top: 6px; }
    .tabs button, .tabs a {
      flex: 1;
      display: flex;
      align-items: center;
      justify-content: center;
      min-height: 44px;
      padding: 0 4px;
      border: 0;
      border-bottom: 2px solid transparent;
      border-radius: 0;
      background: none;
      color: var(--muted);
      font-size: 14px;
      font-weight: 600;
      text-decoration: none;
    }
    .tabs .active { color: var(--text); border-bottom-color: var(--accent); }
    main { padding: 14px 14px max(24px, env(safe-area-inset-bottom)); }

    /* ---- Controls ---- */
    button, select, input {
      font: inherit;
      color: var(--text);
      background: var(--panel-2);
      border: 1px solid var(--line);
      border-radius: 9px;
    }
    button { min-height: 44px; padding: 8px 14px; font-weight: 600; cursor: pointer; }
    button.primary { background: var(--accent); color: #06231a; border-color: transparent; }
    button.ghost { background: transparent; }
    button.danger { background: transparent; color: var(--danger); }
    button.link { min-height: 32px; padding: 4px 0; border: 0; background: none; color: var(--muted); font-weight: 500; text-decoration: underline; }
    button:disabled { opacity: .45; cursor: default; }
    /* 16px: an iPhone zooms the whole page in on any smaller input when it is tapped. */
    input, select { width: 100%; min-height: 44px; padding: 8px 10px; font-size: 16px; }
    input:disabled, select:disabled { opacity: .5; }
    input[type=range] { min-height: 32px; padding: 0; border: 0; background: none; accent-color: var(--accent); }
    label { display: grid; gap: 5px; color: var(--muted); font-size: 13px; }
    label span { font-size: 13px; line-height: 1.4; }
    .switch { grid-template-columns: 1fr auto; align-items: center; gap: 2px 14px; min-height: 44px; color: var(--text); font-size: 15px; cursor: pointer; }
    .switch input { grid-row: 1; grid-column: 2; }
    .switch span { grid-column: 1 / -1; color: var(--muted); }
    .switch input {
      appearance: none;
      position: relative;
      width: 46px;
      min-height: 0;
      height: 28px;
      margin: 0;
      padding: 0;
      border-radius: 99px;
      background: var(--well);
      cursor: pointer;
    }
    .switch input::after { content: ""; position: absolute; top: 3px; left: 3px; width: 20px; height: 20px; border-radius: 50%; background: var(--muted); transition: transform .15s; }
    .switch input:checked { background: var(--accent); }
    .switch input:checked::after { background: #06231a; transform: translateX(18px); }
    .row { display: grid; grid-template-columns: 1fr 1fr; gap: 10px; }
    .row.end { align-items: end; }
    .notice { color: var(--muted); font-size: 13px; }
    .notice:empty { display: none; }
    .notice.warn { color: var(--warn); }

    /* ---- Panels ---- */
    .panel { background: var(--panel); border: 1px solid var(--line); border-radius: var(--radius); padding: 14px; margin-bottom: 12px; }
    .stack { display: grid; gap: 12px; }
    details.panel { padding: 0; }
    details.panel > summary, .sub > summary { display: flex; align-items: center; gap: 10px; list-style: none; cursor: pointer; }
    details.panel > summary { min-height: 56px; padding: 10px 14px; }
    summary::-webkit-details-marker { display: none; }
    details.panel > summary::after, .sub > summary::after, .history-group > summary::after {
      content: "";
      flex: none;
      width: 8px;
      height: 8px;
      margin: -4px 4px 0 0;
      border: solid var(--muted);
      border-width: 0 2px 2px 0;
      transform: rotate(45deg);
    }
    details.panel[open] > summary::after, .sub[open] > summary::after, .history-group[open] > summary::after { margin-top: 4px; transform: rotate(225deg); }
    details.panel > .stack { padding: 2px 14px 16px; }
    .panel-title { flex: 1; min-width: 0; font-weight: 700; }
    .panel-title small { display: block; overflow: hidden; color: var(--muted); font-size: 13px; font-weight: 400; text-overflow: ellipsis; white-space: nowrap; }
    .section-title { margin: 20px 0 8px; font-size: 14px; font-weight: 600; color: var(--muted); }
    .facts { display: grid; grid-template-columns: auto 1fr; gap: 6px 16px; margin: 0; font-size: 14px; }
    .facts dt { color: var(--muted); }
    .facts dd { margin: 0; overflow-wrap: anywhere; }

    /* ---- Status ---- */
    .summary { margin: 2px 0 12px; font-size: 16px; font-weight: 600; }
    .summary.warn { color: var(--warn); }
    .summary small { display: block; color: var(--muted); font-size: 13px; font-weight: 400; }
    .grid { display: grid; grid-template-columns: repeat(auto-fill, minmax(158px, 1fr)); gap: 10px; }
    .card { position: relative; display: flex; flex-direction: column; min-width: 0; padding: 12px; background: var(--panel); border: 1px solid var(--line); border-radius: var(--radius); }
    .card.warn { border-color: var(--warn); }
    .card.danger { border-color: var(--danger); }
    /* The name has the full width; the picture sits beside the reading. */
    .card-head { display: grid; grid-template-columns: minmax(0, 1fr) 46px; column-gap: 8px; margin-bottom: 7px; }
    /* The whole card opens this plant's history: the name is the button, stretched over the card. */
    .name { display: block; grid-column: 1 / -1; width: 100%; min-height: 0; padding: 0; border: 0; background: none; color: var(--text); font-size: 15px; font-weight: 700; line-height: 1.3; text-align: left; overflow-wrap: anywhere; }
    .name span { display: -webkit-box; overflow: hidden; -webkit-box-orient: vertical; -webkit-line-clamp: 2; }
    .name::after { content: ""; position: absolute; inset: 0; border-radius: var(--radius); }
    .name:focus-visible { outline: none; }
    .name:focus-visible::after { outline: 2px solid var(--accent); outline-offset: 2px; }
    .meta { color: var(--muted); font-size: 12px; }
    .art { grid-area: 2 / 2 / span 2; align-self: center; width: 46px; height: 46px; object-fit: contain; image-rendering: pixelated; }
    .level { display: flex; flex-wrap: wrap; align-items: baseline; align-content: flex-start; gap: 0 6px; min-height: 56px; margin-top: 4px; }
    .level strong { font-size: 28px; font-weight: 700; line-height: 1.15; letter-spacing: -.01em; }
    .level strong.word { font-size: 18px; line-height: 1.8; }
    .level span { color: var(--muted); font-size: 13px; }
    .bar { position: relative; height: 10px; border-radius: 999px; background: var(--well); overflow: hidden; }
    .fill { height: 100%; width: 0%; background: var(--accent); border-radius: inherit; }
    .fill.warn { background: var(--warn); }
    /* The physical display's applyLowMoistureBlink() cadence (500 ms full colour, 500 ms muted), so an
       overdue plant reads the same on every surface. Steady when it came sooner than usual, as there. */
    .fill.danger { background: var(--danger); animation: moisture-flash 1s step-end infinite; }
    .fill.steady { animation: none; }
    .fill.muted { background: var(--muted); }
    @keyframes moisture-flash {
      0%, 49% { background: var(--danger); }
      50%, 100% { background: var(--muted); }
    }
    /* Where the reminder comes: the plant's own percent of water left on an MSV4 card, the learned
       watering line on an older probe's. */
    .water-line { position: absolute; top: 0; bottom: 0; width: 2px; margin-left: -1px; background: var(--text); box-shadow: 0 0 0 1px var(--panel); }
    /* Older probes only: the water-now range, a bracket under the meter from the overdue line to the
       watering line. Mirrors drawWaterNowRange() in the sketch. */
    .water-now-range { position: relative; height: 4px; margin-top: 1px; }
    .water-now-range span { position: absolute; top: 0; bottom: 0; border: 2px solid var(--warn); border-top: 0; }
    .card .notice { margin-top: 7px; font-size: 12px; }
    .card-foot { display: flex; align-items: center; gap: 6px; margin-top: auto; padding-top: 10px; color: var(--muted); font-size: 12px; }
    .battery { position: relative; width: 20px; height: 10px; padding: 1px; border: 1px solid var(--muted); border-radius: 3px; }
    .battery::after { content: ""; position: absolute; top: 2px; right: -3px; width: 2px; height: 4px; background: var(--muted); }
    .battery i { display: block; height: 100%; border-radius: 1px; background: var(--accent); }
    .battery i.warn { background: var(--warn); }
    .battery i.danger { background: var(--danger); }
    .card-foot .low { color: var(--danger); font-weight: 600; }

    /* ---- Setup ---- */
    #setupView, #diagnosticsView, #benchView { max-width: 640px; margin-inline: auto; }
    #setupView { display: flex; flex-direction: column; }
    #setupView > .first { order: -1; }
    .plant-edit > summary img { flex: none; width: 34px; height: 34px; object-fit: contain; image-rendering: pixelated; }
    .plant-edit[open] { border-color: rgba(32,201,151,.5); }
    .picture { display: grid; grid-template-columns: 1fr 44px; align-items: center; gap: 10px; }
    .editor-art-preview { width: 44px; height: 44px; object-fit: contain; image-rendering: pixelated; }
    .reminder-mode { display: grid; grid-template-columns: 1fr 1fr; gap: 8px; margin: 0; padding: 0; border: 0; }
    .reminder-mode legend { padding: 0 0 6px; color: var(--muted); font-size: 13px; }
    .reminder-mode label { display: flex; align-items: center; gap: 8px; min-height: 48px; padding: 8px 10px; border: 1px solid var(--line); border-radius: 9px; color: var(--text); font-size: 15px; cursor: pointer; }
    .reminder-mode label:has(input:checked) { border-color: var(--accent); background: rgba(32,201,151,.1); }
    .reminder-mode input { appearance: none; flex: none; width: 20px; height: 20px; min-height: 0; margin: 0; padding: 0; border: 2px solid var(--muted); border-radius: 50%; background: none; cursor: pointer; }
    .reminder-mode input:checked { border: 6px solid var(--accent); }
    .sub { border-top: 1px solid var(--line); }
    .sub > summary { min-height: 44px; color: var(--muted); font-size: 14px; font-weight: 600; justify-content: space-between; }
    .sub > .stack { padding-bottom: 6px; }
    .save-bar {
      position: sticky;
      bottom: 0;
      display: grid;
      grid-template-columns: auto 1fr;
      gap: 8px;
      margin: 12px -14px 0;
      padding: 10px 14px max(10px, env(safe-area-inset-bottom));
      background: rgba(14,20,27,.94);
      backdrop-filter: blur(12px);
      z-index: 2;
    }
    .save-bar .notice { grid-column: 1 / -1; }
    .claim-qr { display: grid; justify-items: center; gap: 8px; }
    .claim-qr img { width: min(200px, 100%); aspect-ratio: 1; padding: 8px; background: #fff; border-radius: 8px; }
    .claim-qr .meta { overflow-wrap: anywhere; text-align: center; }

    /* ---- Diagnostics ---- */
    .diag-head { display: flex; justify-content: space-between; align-items: center; gap: 10px; margin-bottom: 10px; }
    .diag-title { min-width: 0; overflow: hidden; font-weight: 700; text-overflow: ellipsis; white-space: nowrap; }
    .diag-title small { margin-left: 6px; color: var(--muted); font-size: 13px; font-weight: 400; }
    .pill { flex: none; padding: 2px 9px; border: 1px solid currentColor; border-radius: 999px; color: var(--muted); font-size: 12px; font-weight: 600; }
    .pill.good { color: var(--accent); }
    .pill.warn { color: var(--warn); }
    .pill.bad { color: var(--danger); }
    .diag-grid { display: grid; grid-template-columns: repeat(4, minmax(0, 1fr)); gap: 8px; }
    .diag-value { font-size: 14px; font-weight: 600; font-variant-numeric: tabular-nums; white-space: nowrap; }
    .diag-label { color: var(--muted); font-size: 12px; }

    /* ---- History charts ---- */
    /* Every chart is drawn at its real width, so its text is the size written here on any screen. */
    .chart-head { display: flex; align-items: flex-start; justify-content: space-between; gap: 12px; min-height: 42px; margin-bottom: 6px; }
    .chart-title { font-size: 15px; font-weight: 700; line-height: 1.3; }
    .chart-title small { display: block; color: var(--muted); font-size: 13px; font-weight: 400; }
    .chart-latest { flex: none; max-width: 60%; text-align: right; line-height: 1.25; }
    .chart-latest b { display: block; font-size: 18px; font-variant-numeric: tabular-nums; }
    .chart-latest span { color: var(--muted); font-size: 12px; }
    .chart-head:has(+ .chart-legend) { min-height: 0; }
    .chart-legend { display: flex; flex-wrap: wrap; gap: 2px 16px; margin-bottom: 6px; color: var(--muted); font-size: 13px; }
    .chart-legend i { display: inline-block; width: 14px; height: 3px; margin-right: 6px; border-radius: 2px; vertical-align: middle; }
    .chart-legend b { color: var(--text); font-variant-numeric: tabular-nums; }
    .chart-unit-toggle { display: inline-flex; gap: 4px; margin-top: 8px; }
    .chart-unit-toggle button { min-height: 32px; padding: 3px 12px; font-size: 13px; }
    .chart-unit-toggle button.active { border-color: var(--accent); color: var(--accent); }
    .chart-wrap { position: relative; transition: opacity .15s; }
    .loading .chart-wrap { opacity: .4; }
    svg.chart { display: block; width: 100%; overflow: visible; touch-action: pan-y; }
    .chart-grid { stroke: var(--line); stroke-width: 1; }
    .chart-axis { fill: var(--muted); font-size: 11px; paint-order: stroke; stroke: var(--panel); stroke-width: 3px; stroke-linejoin: round; }
    .chart-crosshair { stroke: var(--muted); stroke-width: 1; pointer-events: none; }
    .chart-empty { padding: 14px 0; color: var(--muted); font-size: 14px; }
    .chart-tooltip { position: absolute; z-index: 3; padding: 6px 9px; border-radius: 7px; background: #000; color: #fff; font-size: 12px; line-height: 1.35; opacity: 0; pointer-events: none; transform: translate(-50%, -115%); white-space: nowrap; }
    .chart-tooltip .tt-value { font-weight: 700; }
    .chart-tooltip .tt-time { color: #b8c4ca; }
    .chart-note { margin-top: 8px; font-size: 14px; }
    .chart-help summary { min-height: 40px; display: flex; align-items: center; color: var(--accent); font-size: 14px; font-weight: 600; cursor: pointer; }
    .chart-help p { margin-bottom: 8px; color: var(--muted); font-size: 14px; }
    .chart-help:not([open]) { margin-bottom: -10px; }
    .history-group > summary { display: flex; align-items: center; justify-content: space-between; min-height: 48px; padding: 0 14px 0 2px; font-weight: 700; list-style: none; cursor: pointer; }
    .history-group-hint { flex: 1; margin-left: 8px; color: var(--muted); font-size: 13px; font-weight: 400; }

    /* ---- Bench: MSV3 bring-up probes. Instrument readout, not plant data. Monospace and tabular
       numerals throughout, so a digit changing never reflows the line (about 4 updates a second). ---- */
    .bench-top { display: flex; align-items: baseline; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
    .bench-id { font-weight: 700; }
    .bench-dot { width: 9px; height: 9px; border-radius: 50%; background: var(--muted); display: inline-block; margin-right: 7px; }
    .bench-dot.live { background: var(--accent); }
    .bench-dot.stale { background: var(--danger); }
    .bench-badge { font-size: 12px; color: var(--muted); border: 1px solid var(--line); border-radius: 99px; padding: 2px 8px; margin-left: 6px; white-space: nowrap; }
    .bench-count, .bench-delta, .bench-stat b { font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace; font-variant-numeric: tabular-nums; }
    .bench-count { font-size: clamp(26px, 8vw, 40px); font-weight: 700; margin: 8px 0 2px; }
    .bench-count.novalue { color: var(--muted); font-size: clamp(18px, 5vw, 24px); }
    .bench-delta { font-size: 15px; color: var(--accent); min-height: 21px; }
    .bench-delta.neg { color: var(--warn); }
    .bench-stats { display: grid; grid-template-columns: repeat(auto-fit, minmax(84px, 1fr)); gap: 8px 12px; margin-top: 12px; }
    .bench-stat b { display: block; font-size: 13px; }
    .bench-stat span { color: var(--muted); font-size: 12px; }
    .bench-actions { display: flex; gap: 8px; margin-top: 12px; }
    .bench-actions button { flex: 1; }

    @media (min-width: 700px) {
      .grid { grid-template-columns: repeat(auto-fill, minmax(212px, 1fr)); gap: 12px; }
      .tabs button, .tabs a { flex: none; padding: 0 18px; }
      .tabs { margin-left: auto; }
      .tabs > :first-child { margin-left: -18px; }
    }
    @media (prefers-reduced-motion: reduce) {
      * { transition: none !important; }
      .fill.danger { animation: none; }
    }
  </style>
</head>
<body>
  <header>
    <div class="head-row">
      <h1 id="appTitle">Plant Monitoring Center</h1>
      <span id="statusText" class="live" role="status">Connecting</span>
    </div>
    <nav class="tabs" aria-label="Pages">
      <button id="statusTab" class="active" type="button" aria-current="page">Status</button>
      <button id="historyTab" type="button">History</button>
      <button id="setupTab" type="button">Setup</button>
      <button id="diagnosticsTab" type="button">Diagnostics</button>
    </nav>
  </header>
  <main>
    <section id="statusView">
      <p class="summary" id="statusSummary"></p>
      <div id="statusGrid" class="grid"></div>
    </section>

    <section id="historyView" class="hidden">
      <section class="panel stack">
        <div class="row">
          <label>Plant
            <select id="historySensorSelect"></select>
          </label>
          <label>Time range
            <select id="historyRangeSelect">
              <option value="6">Last 6 hours</option>
              <option value="24">Last 24 hours</option>
              <option value="72">Last 3 days</option>
              <option value="168" selected>Last 7 days</option>
              <option value="336">Last 14 days</option>
              <option value="720">Last 30 days</option>
              <option value="87600">All time</option>
              <option value="custom">Choose dates</option>
            </select>
          </label>
        </div>
        <!-- An exact window (for example 2026-10-29 to 2026-10-31), beside the presets. Shown only for "Choose dates". -->
        <div class="stack hidden" id="historyCustomRangeRow">
          <div class="row">
            <label>From
              <input type="date" id="historyCustomStart">
            </label>
            <label>To
              <input type="date" id="historyCustomEnd">
            </label>
          </div>
          <button type="button" class="primary" id="historyCustomApply">Show these dates</button>
        </div>
        <p class="notice" id="historyNotice" role="status"></p>
      </section>

      <!-- Order set by the maintainer, 2026-12-15: water left, drying speed, temperature, then everything else in
           groups. Water left and drying speed come from the cloud (plant-dashboard water-left-history.ts and
           drying-history.ts), for MSV4 probes. An older probe shows its stored moisture number in their place.
           2026-12-24 (maintainer: "any old experimental moisture metrics on the history tab? I want to clean it up"):
           removed the experimental readings (soil-coupled capacitance, temperature-compensated and bare-normalized FDC),
           the MSV4 moisture number that water left replaced, and the raw FDC, bare-tank, fit-residual and Cp charts.
           The columns they came from are still stored for every reading. Same day: measured and 25 degree resistance
           came back as one chart, so the maintainer can watch how well the temperature correction works. -->
      <section class="panel hidden" id="historyWaterLeftSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Water left</span></h2>
          </div>
          <div class="chart-latest" id="historyWaterLeftLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyWaterLeftChart" role="img"></svg>
          <div class="chart-tooltip" id="historyWaterLeftTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <details class="chart-help">
          <summary>How to read this</summary>
          <p>The lower the line, the drier the soil. 100% is this pot's usual level after watering and draining: the middle of its last three waterings. A wetter watering can go above 100% here. The plant card stops at 100%.</p>
          <p id="historyReminderHelp">Your plant card shows the current reminder. A watering timer uses days since watering.</p>
          <p>A green line marks a detected watering, and the green numbers count the days since. A dashed gray line shows when the probe went into the soil. When the usual level changes, earlier estimates move to match.</p>
        </details>
      </section>

      <section class="panel hidden" id="historyMoistureSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Moisture</span></h2>
          </div>
          <div class="chart-latest" id="historyMoistureLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyMoistureChart" role="img"></svg>
          <div class="chart-tooltip" id="historyMoistureTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <p class="notice">Higher is wetter. This older probe uses its own scale, not a percent.</p>
      </section>

      <section class="panel hidden" id="historyDryingSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Drying speed</span><small>Compared with its fastest day since watering</small></h2>
          </div>
          <div class="chart-latest" id="historyDryingLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyDryingChart" role="img"></svg>
          <div class="chart-tooltip" id="historyDryingTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <p class="chart-note" id="historyDryingSignal"></p>
        <details class="chart-help">
          <summary>How to read this</summary>
          <p>At 50%, the soil is drying half as fast as on its fastest day since watering. This is for information only. It does not set the reminder.</p>
          <p>The shaded area is the first 2 days or so after a watering, while the probe measures its first drying speed.</p>
        </details>
      </section>

      <section class="panel hidden" id="historyTempSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span id="historyTempTitle">Soil temperature</span></h2>
          </div>
          <div class="chart-latest" id="historyTempLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyTempChart" role="img"></svg>
          <div class="chart-tooltip" id="historyTempTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>

      <!-- A group hides itself while none of its charts apply to the selected probe, and remembers open or closed
           in this browser (updateHistoryGroups()). -->
      <details class="history-group" id="historyGroupCorrection">
        <summary>Temperature correction <span class="history-group-hint">soil resistance</span></summary>
      <section class="panel hidden" id="historyMsv4RsoilSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Soil resistance</span></h2>
          </div>
          <div class="chart-latest" id="historyMsv4RsoilLatest"></div>
        </div>
        <div class="chart-legend" id="historyMsv4RsoilLegend"></div>
        <div class="chart-wrap">
          <svg class="chart" id="historyMsv4RsoilChart" role="img"></svg>
          <div class="chart-tooltip" id="historyMsv4RsoilTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <details class="chart-help">
          <summary>How to read this</summary>
          <p>Lower is wetter. Warm soil conducts better, so the measured line falls as the soil warms. The corrected line takes that out at 2% per °C. The less it follows the soil temperature above, the better the correction.</p>
          <p>Some daily movement is real, because soil dries fastest around midday. Compare several days, not one. Water left uses its own correction: 3.3% per °C on resistance and capacitance together.</p>
        </details>
      </section>
      </details>

      <details class="history-group" id="historyGroupDevice">
        <summary>Probe health <span class="history-group-hint">battery, signal</span></summary>
      <section class="panel hidden" id="historyBatterySection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Battery</span></h2>
            <div class="chart-unit-toggle" role="group" aria-label="Battery chart units">
              <button type="button" class="ghost active" id="historyBatteryPercentButton" aria-pressed="true">%</button>
              <button type="button" class="ghost" id="historyBatteryMvButton" aria-pressed="false">mV</button>
            </div>
          </div>
          <div class="chart-latest" id="historyBatteryLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyBatteryChart" role="img"></svg>
          <div class="chart-tooltip" id="historyBatteryTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>

      <section class="panel hidden" id="historyRssiSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Signal at the receiver</span><small>Closer to 0 is stronger. Below -90 is weak.</small></h2>
          </div>
          <div class="chart-latest" id="historyRssiLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyRssiChart" role="img"></svg>
          <div class="chart-tooltip" id="historyRssiTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>

      <section class="panel hidden" id="historyMsv4DieTempSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Board temperature</span><small>At the top of the probe, not in the soil</small></h2>
          </div>
          <div class="chart-latest" id="historyMsv4DieTempLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyMsv4DieTempChart" role="img"></svg>
          <div class="chart-tooltip" id="historyMsv4DieTempTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>
      </details>

      <!-- MSV4 rows (moisture_scale 4) reuse MSV3 columns: raw_fdc_counts is soil resistance in 0.1 ohm,
           board_temp_quarter_c the blade-tip thermistor, raw_moisture_khz the chip temperature in quarter degrees, and
           bare_tank_fdc_counts packs Cm and Cd (msv4Diagnostics()). Column mapping and packet layout:
           MSV4/docs/MSV4_PRODUCTION_FIRMWARE_2026-10-06.md. -->
      <details class="history-group" id="historyGroupRaw">
        <summary>Raw sensor signals <span class="history-group-hint">capacitance</span></summary>
      <section class="panel hidden" id="historyMsv4CdSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Soil capacitance (Cd)</span><small>Higher is wetter. Not zero in air.</small></h2>
          </div>
          <div class="chart-latest" id="historyMsv4CdLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyMsv4CdChart" role="img"></svg>
          <div class="chart-tooltip" id="historyMsv4CdTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>

      <section class="panel hidden" id="historyMsv4CmSection">
        <div class="chart-head">
          <div>
            <h2 class="chart-title"><span>Contact capacitance (Cm)</span><small>How well the blade touches the soil</small></h2>
          </div>
          <div class="chart-latest" id="historyMsv4CmLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyMsv4CmChart" role="img"></svg>
          <div class="chart-tooltip" id="historyMsv4CmTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>
      </details>
    </section>

    <section id="setupView" class="hidden">
      <form id="configForm" novalidate>
        <h2 class="section-title" style="margin-top:4px">Plants</h2>
        <div id="editorList"></div>
        <button class="ghost" id="addPlantButton" type="button" style="width:100%">Add a plant</button>
        <label style="margin-top:14px">Name at the top of the display
          <input id="titleInput" name="title" maxlength="32" autocomplete="off">
        </label>
        <div class="save-bar">
          <p class="notice" id="setupNotice" role="status"></p>
          <button class="ghost" id="reloadButton" type="button" disabled>Undo</button>
          <button class="primary" id="saveButton" type="submit" disabled>No changes to save</button>
        </div>
      </form>

      <h2 class="section-title">Receiver</h2>
      <!-- Moved to the top of Setup, and opened, while the receiver has no home WiFi. -->
      <details class="panel" id="wifiPanel">
        <summary><span class="panel-title">WiFi<small id="wifiStatusText">Loading</small></span></summary>
        <div class="stack">
          <p class="notice" id="wifiHelpText"></p>
          <label>Network name
            <input id="wifiSsidInput" maxlength="63" autocomplete="off" autocapitalize="none" spellcheck="false">
          </label>
          <label>Password
            <input id="wifiPasswordInput" type="password" maxlength="95" autocomplete="new-password" autocapitalize="none" spellcheck="false">
          </label>
          <label class="switch">Show password
            <input id="wifiShowPasswordInput" type="checkbox">
          </label>
          <label class="switch">Use without home WiFi
            <input id="wifiLocalOnlyInput" type="checkbox">
            <span>The receiver keeps its own WiFi, <b class="setup-ssid">the receiver's setup WiFi</b>, and shows your plants there. History and the phone app need home WiFi.</span>
          </label>
          <p class="notice" id="wifiNotice" role="status"></p>
          <div class="row">
            <button type="button" class="danger" id="wifiForgetButton">Forget WiFi</button>
            <button type="button" class="primary" id="wifiSaveButton">Save and restart</button>
          </div>
        </div>
      </details>

      <details class="panel" id="claimPanel">
        <summary><span class="panel-title">Phone app<small>Check your plants away from home</small></span></summary>
        <div class="stack">
          <p class="notice" id="claimNotice" role="status"></p>
          <div class="claim-qr hidden" id="claimQrBox">
            <img id="claimQrImage" alt="QR code that links the phone app to this receiver">
            <div class="meta" id="claimQrText"></div>
          </div>
          <div class="row">
            <button type="button" class="ghost" id="copyClaimUrlButton">Copy link</button>
            <button type="button" class="primary" id="openClaimUrlButton">Open app</button>
          </div>
          <dl class="facts">
            <dt>Receiver ID</dt><dd id="receiverIdText">--</dd>
            <dt>Claim code</dt><dd id="claimCodeText">--</dd>
          </dl>
          <div class="row">
            <button type="button" class="ghost" id="copyReceiverIdButton">Copy ID</button>
            <button type="button" class="ghost" id="copyClaimCodeButton">Copy code</button>
          </div>
        </div>
      </details>

      <details class="panel" id="soundPanel">
        <summary><span class="panel-title">Sound<small id="soundStatusText">Loading</small></span></summary>
        <div class="stack">
          <label class="switch">Play sounds
            <input id="soundEnabledInput" type="checkbox">
            <span>A chime at startup, and a soft one every hour while a plant is overdue for water. Always silent from 8 pm to 10 am.</span>
          </label>
          <label>Volume <span id="soundVolumeValue">--</span>
            <input id="soundVolumeInput" type="range" min="1" max="100" step="1">
          </label>
          <div class="row end">
            <label>Startup sound
              <select id="soundStartupInput"></select>
            </label>
            <button type="button" class="ghost" id="soundPlayStartupButton">Play</button>
          </div>
          <div class="row end">
            <label>Water alert sound
              <select id="soundWaterInput"></select>
            </label>
            <button type="button" class="ghost" id="soundTestButton">Play</button>
          </div>
          <p class="notice" id="soundNotice" role="status"></p>
        </div>
      </details>

      <details class="panel" id="orientationPanel">
        <summary><span class="panel-title">Screen<small id="orientationStatusText">Loading</small></span></summary>
        <div class="stack">
          <label class="switch">Flip the screen upside down
            <input id="displayFlippedInput" type="checkbox">
            <span>For a case that holds the screen the other way up. On the display itself: press and hold, then Flip screen.</span>
          </label>
          <p class="notice" id="orientationNotice" role="status"></p>
        </div>
      </details>
    </section>

    <section id="diagnosticsView" class="hidden">
      <h2 class="section-title" style="margin-top:4px">Probes</h2>
      <div id="diagnosticsList"></div>
      <p class="notice">Signal below -90 dBm is at the edge of range. Missed counts readings that never arrived since the receiver last started.</p>
      <h2 class="section-title">Receiver</h2>
      <section class="panel stack">
        <dl class="facts" id="receiverFacts"></dl>
        <p class="notice" id="cloudNotice"></p>
        <button type="button" class="ghost" id="receiverRefreshButton">Refresh</button>
      </section>
      <button id="benchTab" class="link" type="button">Bench probes (for development)</button>
    </section>

    <!-- Bench: MSV3 bring-up probes. A DIFFERENT DATA SOURCE from every other view here. Those read /data, which
         carries plant sensors only. This reads /bench-data, which carries probes advertising the "MSV3" bench magic,
         deliberately dropped by the dashboard so a board on a desk can never contribute a reading to a plant's
         history. Keep the two apart: nothing in this section may read `readings` and nothing elsewhere may read
         benchProbes. Reached from Diagnostics, not the tab bar (2026-12-24): plant owners have no use for it. -->
    <section id="benchView" class="hidden">
      <section class="panel stack">
        <h2 class="chart-title">Bench probes<small id="benchStatus">connecting...</small></h2>
        <p class="notice">
          Raw FDC2214 readout for probes running <code>MSV3_Probe_Bringup_Test</code>. These are not plant sensors and
          never reach history or the cloud. A probe shows continuously only while it is in <code>bench on</code>. An
          idle one shows for about five seconds a minute.
        </p>
      </section>
      <div id="benchList"></div>
    </section>
  </main>

  <script>
/**
 * qrcode-generator (kazuhikoarase/qrcode-generator), MIT License.
 * Copyright (c) 2009 Kazuhiko Arase. http://www.d-project.com/
 * https://github.com/kazuhikoarase/qrcode-generator
 * Vendored (minified, v1.4.4) so the receiver's local pairing QR code renders
 * fully client-side - no network call, works even in local-only AP mode where
 * the phone has no route to the internet, and never sends the pairing
 * receiverId/claimCode to a third party.
 */
var qrcode=function(){var t=function(t,r){var e=t,n=g[r],o=null,i=0,a=null,u=[],f={},c=function(t,r){o=function(t){for(var r=new Array(t),e=0;e<t;e+=1){r[e]=new Array(t);for(var n=0;n<t;n+=1)r[e][n]=null}return r}(i=4*e+17),l(0,0),l(i-7,0),l(0,i-7),s(),h(),d(t,r),e>=7&&v(t),null==a&&(a=p(e,n,u)),w(a,r)},l=function(t,r){for(var e=-1;e<=7;e+=1)if(!(t+e<=-1||i<=t+e))for(var n=-1;n<=7;n+=1)r+n<=-1||i<=r+n||(o[t+e][r+n]=0<=e&&e<=6&&(0==n||6==n)||0<=n&&n<=6&&(0==e||6==e)||2<=e&&e<=4&&2<=n&&n<=4)},h=function(){for(var t=8;t<i-8;t+=1)null==o[t][6]&&(o[t][6]=t%2==0);for(var r=8;r<i-8;r+=1)null==o[6][r]&&(o[6][r]=r%2==0)},s=function(){for(var t=B.getPatternPosition(e),r=0;r<t.length;r+=1)for(var n=0;n<t.length;n+=1){var i=t[r],a=t[n];if(null==o[i][a])for(var u=-2;u<=2;u+=1)for(var f=-2;f<=2;f+=1)o[i+u][a+f]=-2==u||2==u||-2==f||2==f||0==u&&0==f}},v=function(t){for(var r=B.getBCHTypeNumber(e),n=0;n<18;n+=1){var a=!t&&1==(r>>n&1);o[Math.floor(n/3)][n%3+i-8-3]=a}for(n=0;n<18;n+=1){a=!t&&1==(r>>n&1);o[n%3+i-8-3][Math.floor(n/3)]=a}},d=function(t,r){for(var e=n<<3|r,a=B.getBCHTypeInfo(e),u=0;u<15;u+=1){var f=!t&&1==(a>>u&1);u<6?o[u][8]=f:u<8?o[u+1][8]=f:o[i-15+u][8]=f}for(u=0;u<15;u+=1){f=!t&&1==(a>>u&1);u<8?o[8][i-u-1]=f:u<9?o[8][15-u-1+1]=f:o[8][15-u-1]=f}o[i-8][8]=!t},w=function(t,r){for(var e=-1,n=i-1,a=7,u=0,f=B.getMaskFunction(r),c=i-1;c>0;c-=2)for(6==c&&(c-=1);;){for(var g=0;g<2;g+=1)if(null==o[n][c-g]){var l=!1;u<t.length&&(l=1==(t[u]>>>a&1)),f(n,c-g)&&(l=!l),o[n][c-g]=l,-1==(a-=1)&&(u+=1,a=7)}if((n+=e)<0||i<=n){n-=e,e=-e;break}}},p=function(t,r,e){for(var n=A.getRSBlocks(t,r),o=b(),i=0;i<e.length;i+=1){var a=e[i];o.put(a.getMode(),4),o.put(a.getLength(),B.getLengthInBits(a.getMode(),t)),a.write(o)}var u=0;for(i=0;i<n.length;i+=1)u+=n[i].dataCount;if(o.getLengthInBits()>8*u)throw"code length overflow. ("+o.getLengthInBits()+">"+8*u+")";for(o.getLengthInBits()+4<=8*u&&o.put(0,4);o.getLengthInBits()%8!=0;)o.putBit(!1);for(;!(o.getLengthInBits()>=8*u||(o.put(236,8),o.getLengthInBits()>=8*u));)o.put(17,8);return function(t,r){for(var e=0,n=0,o=0,i=new Array(r.length),a=new Array(r.length),u=0;u<r.length;u+=1){var f=r[u].dataCount,c=r[u].totalCount-f;n=Math.max(n,f),o=Math.max(o,c),i[u]=new Array(f);for(var g=0;g<i[u].length;g+=1)i[u][g]=255&t.getBuffer()[g+e];e+=f;var l=B.getErrorCorrectPolynomial(c),h=k(i[u],l.getLength()-1).mod(l);for(a[u]=new Array(l.getLength()-1),g=0;g<a[u].length;g+=1){var s=g+h.getLength()-a[u].length;a[u][g]=s>=0?h.getAt(s):0}}var v=0;for(g=0;g<r.length;g+=1)v+=r[g].totalCount;var d=new Array(v),w=0;for(g=0;g<n;g+=1)for(u=0;u<r.length;u+=1)g<i[u].length&&(d[w]=i[u][g],w+=1);for(g=0;g<o;g+=1)for(u=0;u<r.length;u+=1)g<a[u].length&&(d[w]=a[u][g],w+=1);return d}(o,n)};f.addData=function(t,r){var e=null;switch(r=r||"Byte"){case"Numeric":e=M(t);break;case"Alphanumeric":e=x(t);break;case"Byte":e=m(t);break;case"Kanji":e=L(t);break;default:throw"mode:"+r}u.push(e),a=null},f.isDark=function(t,r){if(t<0||i<=t||r<0||i<=r)throw t+","+r;return o[t][r]},f.getModuleCount=function(){return i},f.make=function(){if(e<1){for(var t=1;t<40;t++){for(var r=A.getRSBlocks(t,n),o=b(),i=0;i<u.length;i++){var a=u[i];o.put(a.getMode(),4),o.put(a.getLength(),B.getLengthInBits(a.getMode(),t)),a.write(o)}var g=0;for(i=0;i<r.length;i++)g+=r[i].dataCount;if(o.getLengthInBits()<=8*g)break}e=t}c(!1,function(){for(var t=0,r=0,e=0;e<8;e+=1){c(!0,e);var n=B.getLostPoint(f);(0==e||t>n)&&(t=n,r=e)}return r}())},f.createTableTag=function(t,r){t=t||2;var e="";e+='<table style="',e+=" border-width: 0px; border-style: none;",e+=" border-collapse: collapse;",e+=" padding: 0px; margin: "+(r=void 0===r?4*t:r)+"px;",e+='">',e+="<tbody>";for(var n=0;n<f.getModuleCount();n+=1){e+="<tr>";for(var o=0;o<f.getModuleCount();o+=1)e+='<td style="',e+=" border-width: 0px; border-style: none;",e+=" border-collapse: collapse;",e+=" padding: 0px; margin: 0px;",e+=" width: "+t+"px;",e+=" height: "+t+"px;",e+=" background-color: ",e+=f.isDark(n,o)?"#000000":"#ffffff",e+=";",e+='"/>';e+="</tr>"}return e+="</tbody>",e+="</table>"},f.createSvgTag=function(t,r,e,n){var o={};"object"==typeof arguments[0]&&(t=(o=arguments[0]).cellSize,r=o.margin,e=o.alt,n=o.title),t=t||2,r=void 0===r?4*t:r,(e="string"==typeof e?{text:e}:e||{}).text=e.text||null,e.id=e.text?e.id||"qrcode-description":null,(n="string"==typeof n?{text:n}:n||{}).text=n.text||null,n.id=n.text?n.id||"qrcode-title":null;var i,a,u,c,g=f.getModuleCount()*t+2*r,l="";for(c="l"+t+",0 0,"+t+" -"+t+",0 0,-"+t+"z ",l+='<svg version="1.1" xmlns="http://www.w3.org/2000/svg"',l+=o.scalable?"":' width="'+g+'px" height="'+g+'px"',l+=' viewBox="0 0 '+g+" "+g+'" ',l+=' preserveAspectRatio="xMinYMin meet"',l+=n.text||e.text?' role="img" aria-labelledby="'+y([n.id,e.id].join(" ").trim())+'"':"",l+=">",l+=n.text?'<title id="'+y(n.id)+'">'+y(n.text)+"</title>":"",l+=e.text?'<description id="'+y(e.id)+'">'+y(e.text)+"</description>":"",l+='<rect width="100%" height="100%" fill="white" cx="0" cy="0"/>',l+='<path d="',a=0;a<f.getModuleCount();a+=1)for(u=a*t+r,i=0;i<f.getModuleCount();i+=1)f.isDark(a,i)&&(l+="M"+(i*t+r)+","+u+c);return l+='" stroke="transparent" fill="black"/>',l+="</svg>"},f.createDataURL=function(t,r){t=t||2,r=void 0===r?4*t:r;var e=f.getModuleCount()*t+2*r,n=r,o=e-r;return I(e,e,(function(r,e){if(n<=r&&r<o&&n<=e&&e<o){var i=Math.floor((r-n)/t),a=Math.floor((e-n)/t);return f.isDark(a,i)?0:1}return 1}))},f.createImgTag=function(t,r,e){t=t||2,r=void 0===r?4*t:r;var n=f.getModuleCount()*t+2*r,o="";return o+="<img",o+=' src="',o+=f.createDataURL(t,r),o+='"',o+=' width="',o+=n,o+='"',o+=' height="',o+=n,o+='"',e&&(o+=' alt="',o+=y(e),o+='"'),o+="/>"};var y=function(t){for(var r="",e=0;e<t.length;e+=1){var n=t.charAt(e);switch(n){case"<":r+="&lt;";break;case">":r+="&gt;";break;case"&":r+="&amp;";break;case'"':r+="&quot;";break;default:r+=n}}return r};return f.createASCII=function(t,r){if((t=t||1)<2)return function(t){t=void 0===t?2:t;var r,e,n,o,i,a=1*f.getModuleCount()+2*t,u=t,c=a-t,g={"██":"█","█ ":"▀"," █":"▄","  ":" "},l={"██":"▀","█ ":"▀"," █":" ","  ":" "},h="";for(r=0;r<a;r+=2){for(n=Math.floor((r-u)/1),o=Math.floor((r+1-u)/1),e=0;e<a;e+=1)i="█",u<=e&&e<c&&u<=r&&r<c&&f.isDark(n,Math.floor((e-u)/1))&&(i=" "),u<=e&&e<c&&u<=r+1&&r+1<c&&f.isDark(o,Math.floor((e-u)/1))?i+=" ":i+="█",h+=t<1&&r+1>=c?l[i]:g[i];h+="\n"}return a%2&&t>0?h.substring(0,h.length-a-1)+Array(a+1).join("▀"):h.substring(0,h.length-1)}(r);t-=1,r=void 0===r?2*t:r;var e,n,o,i,a=f.getModuleCount()*t+2*r,u=r,c=a-r,g=Array(t+1).join("██"),l=Array(t+1).join("  "),h="",s="";for(e=0;e<a;e+=1){for(o=Math.floor((e-u)/t),s="",n=0;n<a;n+=1)i=1,u<=n&&n<c&&u<=e&&e<c&&f.isDark(o,Math.floor((n-u)/t))&&(i=0),s+=i?g:l;for(o=0;o<t;o+=1)h+=s+"\n"}return h.substring(0,h.length-1)},f.renderTo2dContext=function(t,r){r=r||2;for(var e=f.getModuleCount(),n=0;n<e;n++)for(var o=0;o<e;o++)t.fillStyle=f.isDark(n,o)?"black":"white",t.fillRect(n*r,o*r,r,r)},f};t.stringToBytes=(t.stringToBytesFuncs={default:function(t){for(var r=[],e=0;e<t.length;e+=1){var n=t.charCodeAt(e);r.push(255&n)}return r}}).default,t.createStringToBytes=function(t,r){var e=function(){for(var e=S(t),n=function(){var t=e.read();if(-1==t)throw"eof";return t},o=0,i={};;){var a=e.read();if(-1==a)break;var u=n(),f=n()<<8|n();i[String.fromCharCode(a<<8|u)]=f,o+=1}if(o!=r)throw o+" != "+r;return i}(),n="?".charCodeAt(0);return function(t){for(var r=[],o=0;o<t.length;o+=1){var i=t.charCodeAt(o);if(i<128)r.push(i);else{var a=e[t.charAt(o)];"number"==typeof a?(255&a)==a?r.push(a):(r.push(a>>>8),r.push(255&a)):r.push(n)}}return r}};var r,e,n,o,i,a=1,u=2,f=4,c=8,g={L:1,M:0,Q:3,H:2},l=0,h=1,s=2,v=3,d=4,w=5,p=6,y=7,B=(r=[[],[6,18],[6,22],[6,26],[6,30],[6,34],[6,22,38],[6,24,42],[6,26,46],[6,28,50],[6,30,54],[6,32,58],[6,34,62],[6,26,46,66],[6,26,48,70],[6,26,50,74],[6,30,54,78],[6,30,56,82],[6,30,58,86],[6,34,62,90],[6,28,50,72,94],[6,26,50,74,98],[6,30,54,78,102],[6,28,54,80,106],[6,32,58,84,110],[6,30,58,86,114],[6,34,62,90,118],[6,26,50,74,98,122],[6,30,54,78,102,126],[6,26,52,78,104,130],[6,30,56,82,108,134],[6,34,60,86,112,138],[6,30,58,86,114,142],[6,34,62,90,118,146],[6,30,54,78,102,126,150],[6,24,50,76,102,128,154],[6,28,54,80,106,132,158],[6,32,58,84,110,136,162],[6,26,54,82,110,138,166],[6,30,58,86,114,142,170]],e=1335,n=7973,i=function(t){for(var r=0;0!=t;)r+=1,t>>>=1;return r},(o={}).getBCHTypeInfo=function(t){for(var r=t<<10;i(r)-i(e)>=0;)r^=e<<i(r)-i(e);return 21522^(t<<10|r)},o.getBCHTypeNumber=function(t){for(var r=t<<12;i(r)-i(n)>=0;)r^=n<<i(r)-i(n);return t<<12|r},o.getPatternPosition=function(t){return r[t-1]},o.getMaskFunction=function(t){switch(t){case l:return function(t,r){return(t+r)%2==0};case h:return function(t,r){return t%2==0};case s:return function(t,r){return r%3==0};case v:return function(t,r){return(t+r)%3==0};case d:return function(t,r){return(Math.floor(t/2)+Math.floor(r/3))%2==0};case w:return function(t,r){return t*r%2+t*r%3==0};case p:return function(t,r){return(t*r%2+t*r%3)%2==0};case y:return function(t,r){return(t*r%3+(t+r)%2)%2==0};default:throw"bad maskPattern:"+t}},o.getErrorCorrectPolynomial=function(t){for(var r=k([1],0),e=0;e<t;e+=1)r=r.multiply(k([1,C.gexp(e)],0));return r},o.getLengthInBits=function(t,r){if(1<=r&&r<10)switch(t){case a:return 10;case u:return 9;case f:case c:return 8;default:throw"mode:"+t}else if(r<27)switch(t){case a:return 12;case u:return 11;case f:return 16;case c:return 10;default:throw"mode:"+t}else{if(!(r<41))throw"type:"+r;switch(t){case a:return 14;case u:return 13;case f:return 16;case c:return 12;default:throw"mode:"+t}}},o.getLostPoint=function(t){for(var r=t.getModuleCount(),e=0,n=0;n<r;n+=1)for(var o=0;o<r;o+=1){for(var i=0,a=t.isDark(n,o),u=-1;u<=1;u+=1)if(!(n+u<0||r<=n+u))for(var f=-1;f<=1;f+=1)o+f<0||r<=o+f||0==u&&0==f||a==t.isDark(n+u,o+f)&&(i+=1);i>5&&(e+=3+i-5)}for(n=0;n<r-1;n+=1)for(o=0;o<r-1;o+=1){var c=0;t.isDark(n,o)&&(c+=1),t.isDark(n+1,o)&&(c+=1),t.isDark(n,o+1)&&(c+=1),t.isDark(n+1,o+1)&&(c+=1),0!=c&&4!=c||(e+=3)}for(n=0;n<r;n+=1)for(o=0;o<r-6;o+=1)t.isDark(n,o)&&!t.isDark(n,o+1)&&t.isDark(n,o+2)&&t.isDark(n,o+3)&&t.isDark(n,o+4)&&!t.isDark(n,o+5)&&t.isDark(n,o+6)&&(e+=40);for(o=0;o<r;o+=1)for(n=0;n<r-6;n+=1)t.isDark(n,o)&&!t.isDark(n+1,o)&&t.isDark(n+2,o)&&t.isDark(n+3,o)&&t.isDark(n+4,o)&&!t.isDark(n+5,o)&&t.isDark(n+6,o)&&(e+=40);var g=0;for(o=0;o<r;o+=1)for(n=0;n<r;n+=1)t.isDark(n,o)&&(g+=1);return e+=Math.abs(100*g/r/r-50)/5*10},o),C=function(){for(var t=new Array(256),r=new Array(256),e=0;e<8;e+=1)t[e]=1<<e;for(e=8;e<256;e+=1)t[e]=t[e-4]^t[e-5]^t[e-6]^t[e-8];for(e=0;e<255;e+=1)r[t[e]]=e;var n={glog:function(t){if(t<1)throw"glog("+t+")";return r[t]},gexp:function(r){for(;r<0;)r+=255;for(;r>=256;)r-=255;return t[r]}};return n}();function k(t,r){if(void 0===t.length)throw t.length+"/"+r;var e=function(){for(var e=0;e<t.length&&0==t[e];)e+=1;for(var n=new Array(t.length-e+r),o=0;o<t.length-e;o+=1)n[o]=t[o+e];return n}(),n={getAt:function(t){return e[t]},getLength:function(){return e.length},multiply:function(t){for(var r=new Array(n.getLength()+t.getLength()-1),e=0;e<n.getLength();e+=1)for(var o=0;o<t.getLength();o+=1)r[e+o]^=C.gexp(C.glog(n.getAt(e))+C.glog(t.getAt(o)));return k(r,0)},mod:function(t){if(n.getLength()-t.getLength()<0)return n;for(var r=C.glog(n.getAt(0))-C.glog(t.getAt(0)),e=new Array(n.getLength()),o=0;o<n.getLength();o+=1)e[o]=n.getAt(o);for(o=0;o<t.getLength();o+=1)e[o]^=C.gexp(C.glog(t.getAt(o))+r);return k(e,0).mod(t)}};return n}var A=function(){var t=[[1,26,19],[1,26,16],[1,26,13],[1,26,9],[1,44,34],[1,44,28],[1,44,22],[1,44,16],[1,70,55],[1,70,44],[2,35,17],[2,35,13],[1,100,80],[2,50,32],[2,50,24],[4,25,9],[1,134,108],[2,67,43],[2,33,15,2,34,16],[2,33,11,2,34,12],[2,86,68],[4,43,27],[4,43,19],[4,43,15],[2,98,78],[4,49,31],[2,32,14,4,33,15],[4,39,13,1,40,14],[2,121,97],[2,60,38,2,61,39],[4,40,18,2,41,19],[4,40,14,2,41,15],[2,146,116],[3,58,36,2,59,37],[4,36,16,4,37,17],[4,36,12,4,37,13],[2,86,68,2,87,69],[4,69,43,1,70,44],[6,43,19,2,44,20],[6,43,15,2,44,16],[4,101,81],[1,80,50,4,81,51],[4,50,22,4,51,23],[3,36,12,8,37,13],[2,116,92,2,117,93],[6,58,36,2,59,37],[4,46,20,6,47,21],[7,42,14,4,43,15],[4,133,107],[8,59,37,1,60,38],[8,44,20,4,45,21],[12,33,11,4,34,12],[3,145,115,1,146,116],[4,64,40,5,65,41],[11,36,16,5,37,17],[11,36,12,5,37,13],[5,109,87,1,110,88],[5,65,41,5,66,42],[5,54,24,7,55,25],[11,36,12,7,37,13],[5,122,98,1,123,99],[7,73,45,3,74,46],[15,43,19,2,44,20],[3,45,15,13,46,16],[1,135,107,5,136,108],[10,74,46,1,75,47],[1,50,22,15,51,23],[2,42,14,17,43,15],[5,150,120,1,151,121],[9,69,43,4,70,44],[17,50,22,1,51,23],[2,42,14,19,43,15],[3,141,113,4,142,114],[3,70,44,11,71,45],[17,47,21,4,48,22],[9,39,13,16,40,14],[3,135,107,5,136,108],[3,67,41,13,68,42],[15,54,24,5,55,25],[15,43,15,10,44,16],[4,144,116,4,145,117],[17,68,42],[17,50,22,6,51,23],[19,46,16,6,47,17],[2,139,111,7,140,112],[17,74,46],[7,54,24,16,55,25],[34,37,13],[4,151,121,5,152,122],[4,75,47,14,76,48],[11,54,24,14,55,25],[16,45,15,14,46,16],[6,147,117,4,148,118],[6,73,45,14,74,46],[11,54,24,16,55,25],[30,46,16,2,47,17],[8,132,106,4,133,107],[8,75,47,13,76,48],[7,54,24,22,55,25],[22,45,15,13,46,16],[10,142,114,2,143,115],[19,74,46,4,75,47],[28,50,22,6,51,23],[33,46,16,4,47,17],[8,152,122,4,153,123],[22,73,45,3,74,46],[8,53,23,26,54,24],[12,45,15,28,46,16],[3,147,117,10,148,118],[3,73,45,23,74,46],[4,54,24,31,55,25],[11,45,15,31,46,16],[7,146,116,7,147,117],[21,73,45,7,74,46],[1,53,23,37,54,24],[19,45,15,26,46,16],[5,145,115,10,146,116],[19,75,47,10,76,48],[15,54,24,25,55,25],[23,45,15,25,46,16],[13,145,115,3,146,116],[2,74,46,29,75,47],[42,54,24,1,55,25],[23,45,15,28,46,16],[17,145,115],[10,74,46,23,75,47],[10,54,24,35,55,25],[19,45,15,35,46,16],[17,145,115,1,146,116],[14,74,46,21,75,47],[29,54,24,19,55,25],[11,45,15,46,46,16],[13,145,115,6,146,116],[14,74,46,23,75,47],[44,54,24,7,55,25],[59,46,16,1,47,17],[12,151,121,7,152,122],[12,75,47,26,76,48],[39,54,24,14,55,25],[22,45,15,41,46,16],[6,151,121,14,152,122],[6,75,47,34,76,48],[46,54,24,10,55,25],[2,45,15,64,46,16],[17,152,122,4,153,123],[29,74,46,14,75,47],[49,54,24,10,55,25],[24,45,15,46,46,16],[4,152,122,18,153,123],[13,74,46,32,75,47],[48,54,24,14,55,25],[42,45,15,32,46,16],[20,147,117,4,148,118],[40,75,47,7,76,48],[43,54,24,22,55,25],[10,45,15,67,46,16],[19,148,118,6,149,119],[18,75,47,31,76,48],[34,54,24,34,55,25],[20,45,15,61,46,16]],r=function(t,r){var e={};return e.totalCount=t,e.dataCount=r,e},e={};return e.getRSBlocks=function(e,n){var o=function(r,e){switch(e){case g.L:return t[4*(r-1)+0];case g.M:return t[4*(r-1)+1];case g.Q:return t[4*(r-1)+2];case g.H:return t[4*(r-1)+3];default:return}}(e,n);if(void 0===o)throw"bad rs block @ typeNumber:"+e+"/errorCorrectionLevel:"+n;for(var i=o.length/3,a=[],u=0;u<i;u+=1)for(var f=o[3*u+0],c=o[3*u+1],l=o[3*u+2],h=0;h<f;h+=1)a.push(r(c,l));return a},e}(),b=function(){var t=[],r=0,e={getBuffer:function(){return t},getAt:function(r){var e=Math.floor(r/8);return 1==(t[e]>>>7-r%8&1)},put:function(t,r){for(var n=0;n<r;n+=1)e.putBit(1==(t>>>r-n-1&1))},getLengthInBits:function(){return r},putBit:function(e){var n=Math.floor(r/8);t.length<=n&&t.push(0),e&&(t[n]|=128>>>r%8),r+=1}};return e},M=function(t){var r=a,e=t,n={getMode:function(){return r},getLength:function(t){return e.length},write:function(t){for(var r=e,n=0;n+2<r.length;)t.put(o(r.substring(n,n+3)),10),n+=3;n<r.length&&(r.length-n==1?t.put(o(r.substring(n,n+1)),4):r.length-n==2&&t.put(o(r.substring(n,n+2)),7))}},o=function(t){for(var r=0,e=0;e<t.length;e+=1)r=10*r+i(t.charAt(e));return r},i=function(t){if("0"<=t&&t<="9")return t.charCodeAt(0)-"0".charCodeAt(0);throw"illegal char :"+t};return n},x=function(t){var r=u,e=t,n={getMode:function(){return r},getLength:function(t){return e.length},write:function(t){for(var r=e,n=0;n+1<r.length;)t.put(45*o(r.charAt(n))+o(r.charAt(n+1)),11),n+=2;n<r.length&&t.put(o(r.charAt(n)),6)}},o=function(t){if("0"<=t&&t<="9")return t.charCodeAt(0)-"0".charCodeAt(0);if("A"<=t&&t<="Z")return t.charCodeAt(0)-"A".charCodeAt(0)+10;switch(t){case" ":return 36;case"$":return 37;case"%":return 38;case"*":return 39;case"+":return 40;case"-":return 41;case".":return 42;case"/":return 43;case":":return 44;default:throw"illegal char :"+t}};return n},m=function(r){var e=f,n=t.stringToBytes(r),o={getMode:function(){return e},getLength:function(t){return n.length},write:function(t){for(var r=0;r<n.length;r+=1)t.put(n[r],8)}};return o},L=function(r){var e=c,n=t.stringToBytesFuncs.SJIS;if(!n)throw"sjis not supported.";!function(){var t=n("友");if(2!=t.length||38726!=(t[0]<<8|t[1]))throw"sjis not supported."}();var o=n(r),i={getMode:function(){return e},getLength:function(t){return~~(o.length/2)},write:function(t){for(var r=o,e=0;e+1<r.length;){var n=(255&r[e])<<8|255&r[e+1];if(33088<=n&&n<=40956)n-=33088;else{if(!(57408<=n&&n<=60351))throw"illegal char at "+(e+1)+"/"+n;n-=49472}n=192*(n>>>8&255)+(255&n),t.put(n,13),e+=2}if(e<r.length)throw"illegal char at "+(e+1)}};return i},D=function(){var t=[],r={writeByte:function(r){t.push(255&r)},writeShort:function(t){r.writeByte(t),r.writeByte(t>>>8)},writeBytes:function(t,e,n){e=e||0,n=n||t.length;for(var o=0;o<n;o+=1)r.writeByte(t[o+e])},writeString:function(t){for(var e=0;e<t.length;e+=1)r.writeByte(t.charCodeAt(e))},toByteArray:function(){return t},toString:function(){var r="";r+="[";for(var e=0;e<t.length;e+=1)e>0&&(r+=","),r+=t[e];return r+="]"}};return r},S=function(t){var r=t,e=0,n=0,o=0,i={read:function(){for(;o<8;){if(e>=r.length){if(0==o)return-1;throw"unexpected end of file./"+o}var t=r.charAt(e);if(e+=1,"="==t)return o=0,-1;t.match(/^\s$/)||(n=n<<6|a(t.charCodeAt(0)),o+=6)}var i=n>>>o-8&255;return o-=8,i}},a=function(t){if(65<=t&&t<=90)return t-65;if(97<=t&&t<=122)return t-97+26;if(48<=t&&t<=57)return t-48+52;if(43==t)return 62;if(47==t)return 63;throw"c:"+t};return i},I=function(t,r,e){for(var n=function(t,r){var e=t,n=r,o=new Array(t*r),i={setPixel:function(t,r,n){o[r*e+t]=n},write:function(t){t.writeString("GIF87a"),t.writeShort(e),t.writeShort(n),t.writeByte(128),t.writeByte(0),t.writeByte(0),t.writeByte(0),t.writeByte(0),t.writeByte(0),t.writeByte(255),t.writeByte(255),t.writeByte(255),t.writeString(","),t.writeShort(0),t.writeShort(0),t.writeShort(e),t.writeShort(n),t.writeByte(0);var r=a(2);t.writeByte(2);for(var o=0;r.length-o>255;)t.writeByte(255),t.writeBytes(r,o,255),o+=255;t.writeByte(r.length-o),t.writeBytes(r,o,r.length-o),t.writeByte(0),t.writeString(";")}},a=function(t){for(var r=1<<t,e=1+(1<<t),n=t+1,i=u(),a=0;a<r;a+=1)i.add(String.fromCharCode(a));i.add(String.fromCharCode(r)),i.add(String.fromCharCode(e));var f,c,g,l=D(),h=(f=l,c=0,g=0,{write:function(t,r){if(t>>>r!=0)throw"length over";for(;c+r>=8;)f.writeByte(255&(t<<c|g)),r-=8-c,t>>>=8-c,g=0,c=0;g|=t<<c,c+=r},flush:function(){c>0&&f.writeByte(g)}});h.write(r,n);var s=0,v=String.fromCharCode(o[s]);for(s+=1;s<o.length;){var d=String.fromCharCode(o[s]);s+=1,i.contains(v+d)?v+=d:(h.write(i.indexOf(v),n),i.size()<4095&&(i.size()==1<<n&&(n+=1),i.add(v+d)),v=d)}return h.write(i.indexOf(v),n),h.write(e,n),h.flush(),l.toByteArray()},u=function(){var t={},r=0,e={add:function(n){if(e.contains(n))throw"dup key:"+n;t[n]=r,r+=1},size:function(){return r},indexOf:function(r){return t[r]},contains:function(r){return void 0!==t[r]}};return e};return i}(t,r),o=0;o<r;o+=1)for(var i=0;i<t;i+=1)n.setPixel(i,o,e(i,o));var a=D();n.write(a);for(var u=function(){var t=0,r=0,e=0,n="",o={},i=function(t){n+=String.fromCharCode(a(63&t))},a=function(t){if(t<0);else{if(t<26)return 65+t;if(t<52)return t-26+97;if(t<62)return t-52+48;if(62==t)return 43;if(63==t)return 47}throw"n:"+t};return o.writeByte=function(n){for(t=t<<8|255&n,r+=8,e+=1;r>=6;)i(t>>>r-6),r-=6},o.flush=function(){if(r>0&&(i(t<<6-r),t=0,r=0),e%3!=0)for(var o=3-e%3,a=0;a<o;a+=1)n+="="},o.toString=function(){return n},o}(),f=a.toByteArray(),c=0;c<f.length;c+=1)u.writeByte(f[c]);return u.flush(),"data:image/gif;base64,"+u};return t}();qrcode.stringToBytesFuncs["UTF-8"]=function(t){return function(t){for(var r=[],e=0;e<t.length;e++){var n=t.charCodeAt(e);n<128?r.push(n):n<2048?r.push(192|n>>6,128|63&n):n<55296||n>=57344?r.push(224|n>>12,128|n>>6&63,128|63&n):(e++,n=65536+((1023&n)<<10|1023&t.charCodeAt(e)),r.push(240|n>>18,128|n>>12&63,128|n>>6&63,128|63&n))}return r}(t)},function(t){"function"==typeof define&&define.amd?define([],t):"object"==typeof exports&&(module.exports=t())}((function(){return qrcode}));
  </script>

  <script>
    // TREEBEARD_ART_CATALOG_BEGIN
    const artOptions = [
      ["cactus_cluster", "Cactus Cluster"],
      ["color_bonsai_bowl", "Color Bonsai Bowl"],
      ["color_grass_planter", "Color Grass Planter"],
      ["color_hanging_clump", "Color Hanging Clump"],
      ["color_hanging_vine", "Color Hanging Vine"],
      ["color_round_pot", "Color Round Pot"],
      ["color_vine_pot", "Color Vine Pot"],
      ["color_zigzag_pot", "Color Zigzag Pot"],
      ["cup_plant", "Cup Plant"],
      ["monstera", "Monstera"],
      ["spindly", "Spindly"],
      ["sprout_pot", "Sprout Pot"],
      ["wide_planter", "Wide Planter"],
    ];
    const artImages = {
      "cactus_cluster": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAC0UlEQVR4nO2dMUscQRzF/xeC2KS0ksNGVDiwsLlU6dIEDrtAxC/gN0hn6zfYLyAKtkKadKlyTYrAgQlJIcHK0kYs1DI3b//szO6+3R2S9+vGGWeHx/Dmv4+5u9GTPdlQTDfWKh8+v74d9bUWFi+GXsC/hgQlI0HJvOzzYeiZ65eHQf+fT3fh+KLssbn7qnYoGQlKRoKS6dVDYzx8WQTt1QZzoE+j53q1L9OXtUPJSFAyEpRMrx5a8rNZ6GcrR/vB+HtnjqlVv/9jbYvPwH4c09ZPtUPJSFAyEpSMBCWTVTjy++PXoL3yZlKeZPEraMYClofJZmW/mdl4aQ48xMzqHVTaoWQkKBkJSobmobFQIgXXM4F78MSb2WnQRs9EMIAxM7sp/vqyCvvMkKBkJCiZxh4aqym9eg7HxPzP89TVunUoeKY35/rJ68p1qw4dEAlKRoKSGaVeFqt7ScGr99C/xu9eBW301EcInL15Y56Kc3oB8/IY1aGZIUHJSFAyyR6KoKfiO3YK6H+MOZqgiw4ZI0HJSFAyEpRMcjjSRWG/HEqYlYtw75BqW8hjPxvtUDISlIwEJUMr7FO8KjYGPdMr2tsGyhjI4DoUjmSGBCUjQck09lAk5aJDLFBBv/Nq2baBiufLCkcyRoKSkaBkaB6KeJ9YO/rwNmh/+/6zco754rr0N9Wh/xkSlIwEJSNByQz68e6D97OgfXZxGbSnk43S/8whUBlj4FJAAB0Jsdloh5KRoGQkKJmsviJjb3er9pgCPBFfHmL9ZmbF+efUJUbRDiUjQclIUDK9eujOznbr8VdXP4K254lV/f4a5KHZIkHJSFAyWdWhTUBPRI+t69tt0Q4lI0HJSFAyEpTMoIcSHiB1+7t4Zlu0Q8lIUDISlExnHurevjsOb5PEgo2UcKQuXpis23cZI0HJdHZZLIXYz/90Qdc/faEdSkaCkpGgZCQomWdF7hfA1f0ktAAAAABJRU5ErkJggg==",
      "color_bonsai_bowl": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAADoklEQVR4nO2aS2jVQBSG/2t144MKUrDUuyiKKCj4QpAKorh040bFnVAQV9aFiiCIIIh1U1eiFHQlKoIbl6IIFuHio6BQKRUFlRZEsPhAkBIX4VByesdJvP9kcsv5Npck0yScfvxnMkktQQKDx4LYNzDfsIKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSsYKSWRjz4vuObUoAoG/7OgDAmSO3awDQP7grAYDhU09q0W7uPzFDydRCvvUUAx9cHa0127+ytzMzfur9NIBZY0cabzPH5TwXbxxKgFmjq4QZSiaooYLLyNVd3QCAd18mc53HNb5KWWuGkgnS5aVLC31daSZqs2Q7r6l5x8fMWDOUTNAMFVN1986bmRqXmfr8Mbu/GUqGaqjOTo2YpLs9G+n6rnlwSMxQMkEyVLqsPOkUNTJv1/dlqly3zHmqGUqGaqjOLJ+p2rBWzfSNL6P7m6FkKIaKiWKMr5u7DOu4/x0AMLN/WUv3E3NeaoaSoWaoNjUvYuyH6+MAgPX1xQCAhyt+ZMYVNV6QLq+f3ELMT81QMkHmodqEntH0/+bLRtd4yVYx9822jqZ/n3deqvczTTVDyVDXQyVDpxpZI2Z60+OuLi6m7P26NN1RT3/Gcpop5DVTTA6BGUomyDzUxYbnMwDcps0xVSFdX4xr9Z1UiGd8M5RMkC7vesup0V1dslIjZko31ufXWekzVx9ndnszlEzQ1SZtksscyVYXA3efNjVHX0+/MfCZavPQNqCUL0dcq1HajKEDO5vejMtQ4eaJ9Pz3fv/7DUHIZ3jBDCVTiqGC7y3k0R1bEmBut3cZKmZ++/wps3/s4y8AwLVnL+3LkXanVEN9uAxd3rMKwFwThZhGasxQMlG/sc9LlTLShxlKplIZKriyVPDNS2NihpKpZIZKNg7Vmz85VRkzlEwlM/Ty8c0JAEw00qh0Zemf7p8AgJNXXlUmU81QMpUwVIwUFk0uyRyXeafLVKEK3d8MJRPVUG2mRkyVrPRtCzEz1QwlU4qhZ4cPZi7S+Xo8+DUBYHrj2sz2hf479gVzuxHUUDGzLCN9iLEhTTVDyZTyLK+zbD5jhpIppcvvPrym0EX69mzNNW7k0YtC9/H41oR1+XajkuuhRc1zMXD6HABg6NJ5yvnyYIaSqaShrRLDTMEMJVPqalPRbs+ijO4umKFkoqyH6tWnUJSxuqQxQ8n8BcJ11t30J97TAAAAAElFTkSuQmCC",
      "color_grass_planter": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAFN0lEQVR4nO1dPWsbSRh+Nhg3F8ifCFjlmhxqZBBOdQYV7myuE6RR5cqFIGWICleu1ATUHUqXQnBX3SE4NeIOq5Th/sRxSSMEk8J+V69Gs5+aeUfSzWOMV7vzsfvs+z27MhT24+fj4Er5PociPy+wR+gNrlVvcK1o2/f5mLBXhO4DIoXdudFc6rrtYUSfu+1hZDrO+/HPPrFThBJ0dSayWp1YAcCoP4uKtPeBI5eDp0lU3rG8/VnwLanBhlqGGKFZXplUmdBtD6PJdF5q/Ml0jrJ9XMCbhJpUk4dF+wpRQrPIyiOyDNG8rS79rhFsqGU49fJ6rKjbOD2+rOqhu+1hRJKoZ1IN1IB+pdOvBKeEcvCL1jGZzjdiSxMa9drTRn8zmE+OYfNGbnHapRFU3jLEJDQPrU6sikgpsCl1rU6sMH3aLjqGK4gTakofR/1Zqjkg8NyePvPjOpHJeFMLJ10Coiq/jfQUSVVtz1kFwYZahnOVrypZOrKiBNM85PV7ddnSnqgN7Q2ulSubZrNitQ2cE2oqDqchrd6Z194EX4WSYEMtQ4zQbnsYcfXTpStPKk0S3qjXkl8O6YIIh3gcSsTxi07IyrGvPPUsOo80dkLlSXJJ2kzSSEVnk23Mcjx6jdV1br8ThB4SvObyacvGwHo6Stt6bJnmyRv1VcmOxpWqOjknlEhp1Gu5MWFeqKM7tazgPa3G6joudb6M3EAttx1dpMlhFelHc9E+U31VKi4NNtQynBJaVb2ax9W10veqqXMJ1QN6jrQwaLwwc7KNc8kKyWwiqLxliBGqS6KeLnIUUXmSNu6MijikvfbyeUhLJccLhducvmkrpTwG9QFvhHbbw+ju5tRoz0hC6S/VUbctUFftWwbBhlqGV0LHC2X06LSPH8+yuRyT6dxr6LQTD4uR6qe9lKCrK3/shtrd3Zyqu5tT5bs2KvYEs56C9gbXatRepZrcCREp3NtzT908jnB7/xD16qvxSZJHBlspWRsNNtQyRJ++K9qe2pLUkfTS/slUYamNt026ahPiYdMqVDpJ9ulk6LVRYN0pNY8jLLF+w5bx03j0VJ6vdSWnKm963WUZnyQXTxgvFPSY9Gj2iOZxlJB9NHtMsqHxQq2ReXdzqo5mj0kbAEnf8CjOnkP0URwOLmGj/syYNek2lGCylyap533LPkRRFWL1UNom1SwCUlu6Ka1OrHyuuReBc5UnAnUi0vL4NCzjk4TgZXxitM/8FUZufyVvQrChliGQKT3ZtgYA9IHb+4cIMEso7aM2BL0yRZKYJeX6GFLe3uuaEs/FdQLKQO+rOy3JoF9sTWkynZeyZVkE560t8QpWqxOrtDUqFwg21DLECB31Z5GE6ul2VTpbEs3lxwuFMQXY95vBPHdYWSpvyvX5HDxRKLI+ZRNB5S1D/D0lHnDrKJMJpT2rpI8tXRzZiVcTTSS2OrFqgmU6i9UxMhvJ2hPrT318QZzQNRIWxdqWBb8BkvYTCDbUOsS+t+n859cKAH549VJkPsK3f78CAP745R8RWyCu8nSBhwoxlf9PaiLPcwcbahmi333347MdlcZfQvYT8PBlgu8/XSkA+O33v53O89PbNwCAD+8+/z8Ce7rgQ0OwoZYhSiip+yHPKUaoDzJ9zB1U3jICoZZxsIRenl3g8uxCfN6DJdQXAqGWsRMVe9u4PLvAlz9/9TK3aOrpK3SSTD9FVV46r/YxZ7ChliFuQyfPVaYGK45k7eP7TfuKtJWEePnuXLgmKrWWRPD2z1VcEytNJCHYUMsIhFrGdxzjr7rnj5H5AAAAAElFTkSuQmCC",
      "color_hanging_clump": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAFLklEQVR4nO2cv28cRRTHv4ei/AEUpERK48NIyJVFfoi0KQ6BoeCaRLKorqKNEY6sEOXSUrmKTjKNmyQgUrhFwhC5OkXC3DVILpMif0AEGorjnWffzczO7rzZ25zex03WOzu7nnzmzc/djoHBMnj6+z0DAFtX73b4udsPNw0AHNw5WThXdu2yeWfZD7BqXFjWjSfTUwDAcNQ3ALCzfVhqKplJ18YwHPWNK+9cqKHCLM3Q7to6gDjbyNQPppdL05Lx/D5NkbVA+R9nVz1qUHga4LyKzwvyUrEgY6owFWTTDZdWeWE6ObtNrkbEZxfZCPgN/evl3wvXvT57Uzh+tj/2Nm48/xyoocJkjaEUv1ym9gYbBgDeff/iwnVkFNm3c6dotX2ert/6pDfLF7N8yVRuZ27UUGFEY6jPBopZZCVwbiZZaJvKfxc65j0Aat0f/fhkId+csZNQQ4XJ0spzU22jXEbaaWxi0hDXNruFY+oRvD5742z5c6GGCiNq6P29F8mZPX95Gx9fOvCeA+A8T+fI1H/Pvi297ru9j8TNzVLlb258bwDg+uefAQB+++ln0DH9m+BpLlx5jH/++NJ7DjgvGDsvSkuFR3m4zvFQItlYaZUXRsRQ3gi9Ovy0dl62oaE0AJzpYs65BhOAjKlqqDDJQ09XZ/69/i8A0kwNQfbF2OxCJ0feIpINjfnfplY/lhvf/Fk4/vWHDys+VZGj8e5s6HvlcfaJEjVUmKwTzARNisTGO2qN+XCSTK3Syh+Ndzt0f55fjtVQNVQYkQlm30ojTaERR+PdTtV4akOx9fikPC3FTddzxewJqEtygdqF6StIe7aHqiT9LlTAvDGKqeqc3mDDzO+/XzxHKwmSaJUXJtlQV3V5NHhSWNcJQVWzbihI6RLlWLNXQ4XJ0m1y7QYBgOOTSam19/deGN/8Jf+9PZ9JXSPKn+KjHc/L7j0c9U3qjhM1VBjRdfl5BxrdsqQLkNXPAxb3BrPqFJpp53sAnu2P5x17bjGnu7ZeaaukCzVUGBFD7fV2wN9R5umAczMpdh2fTLz3IbNcptGwMmSY73rb6tROvhoqzNI23M5HKdPZcWrs4oRM46Zem1aP+T5qF6hdTagRClVXoNhA8D+CCsAVFjhUvZ/eumeoe1Plevt5gMUNZilolRemtqFURbtr6wsbs8reMwJkZnikw4QEaqgwyY2StCV2nCXjfabHvuFB+ZR17CVQQ4WpbKhv4gNYfNkgJpbGwPOh+JtjgjgVNVSYyobydZmd7cMO7/vl2pnBTY2ZYot5acHVr61L5QIN3TBm0YsefrhZnpaHkNxMpqfJr45rlRdGZCz/9a0vAMgszxZWKf8nJYTY1/qGpfScw1Hf6HxoyxAx1B6G2secUJcrFYlOuz1jX7eWqaHCiBhqx6DYtLkIDSZCM/7ArGWv8xkOGzVUGNEC7a6tBycsmvyYSl22rt7tpHTu1VBhRNeUQt8RaZrUiZm6tSnLIl1q1c6xb7Op+2iVF6aRPfZV6A02DB/KxhjEu0Kuj8IQvpAkYaoaKszSNjqE4EPZKpB9B9vlK67cVInv5KmhwrTSUKLK8I+/gxQDt3E46pvUll8NFaZ1rTzg/06oyxoeB2l/VZMfbrFRQ4VpZQwNfeKt7bSyQIkqsz51tjPmQKu8MFqgwmiBCtPqGBpD21YB1FBhWtmxT4F3tZo2WA0V5q2PoZyUqT8J1FBhVrZAJ9NTTKanja/ArlyV5/vvm54HWFlDl4ZZ8Z8Ho69Mk/dTQ4X5D80TmKjN9filAAAAAElFTkSuQmCC",
      "color_hanging_vine": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAGqklEQVR4nO1cMWgbSRR9exwuDleCkHTigrHWAhM1J4MWjuNCiiNqnOZUxAaTSm0quzFExUlVWldGYKdIJTWCK0LCcSBBVBkCOimEO9z5MLgyV7iZK8xfz45m1rvSzOzK2adGuzs7kp7e/P/n/5kFQ/KvzuAVE89ttX6YOtcZvGKytml6fYMUYDwZoTtosO6gwfjz260y226VGQB0Bw02nowwnoyU/Yj3J4FUEHqX8G3SX4AQprztVpmtTR5Kr5Eqx5MRMDHz3eLAukK7gwZrtmuBobm389YR2x3tDv1zmz9W/XZiW94MyPqxDYfBrtkhMt1CEQCwWdkPkEA282h36ND7tfsP8de/fwf6uTi9AgD0Dk6k91Mf2n/ALbBOKHBDKnCtqmq9xHL5pal2ImlE1sXpFXL5JRztDp1qvcSoDU8mkAyhmVPSDCsKlSmHlAUAufySr0ZSKqmQf792/8YxuYUiun/2fBWKKk9CnYDFIc+TKiOLv0ZQnffKLoAbUvk2ok21DSuE/rz/4NYPefL9T4Hjd//8ETj+7vwB/rt3NtVe1g6A3/ZD48wqwZkN1QxrQ/7e42UGAOveMj71L7HuLQMAPvUv8fJ5NdC2Pxzj4+cvgTbr3rKvvo+fvwAAXj6voj8c++eobwDYWF1BEjbVOKFkO39/p54J8YS+ftPDxuqKT5oM/PWN1RUAmGovEgrYIdXo1JN3RL88uQ7kRWKJzNdvetCNLA69AzCqUJVCyJ4CamWKZgBQD28e5+8vr+PS1VIiqbxEFErEqCASJjotFc7fXzrVeolV6yXmlV2ISRgbMJ6+C6TXAN8rk5J4tfLoD8d+AA8EPboM1B/BLRQxnox8Um1loowSSll2AAEy+NnMxuoKegcnjoxY3hzIPL+o9Gq9xPy+D4KfbwuZU9IMowrlc518mk3WloasP009hx/Yy44/NM6c2xzPZmXfsV1nsjZTEh0EmQAVwYHhKzkWz3UHDXZ43PGvyfpttmvMLRSnkto6YWXI86m629Bs15iMPBWoWjqejCD+AWJbclQmkdlQzTAeNpFSxLBFVNBtMWPv4MQR7TAfVqna8ybBhsdPRRl5ngA8rOLJ/wnexFW20wkjhPLBvAdXGpCTcqr1EvNwozQq2sn6JUV2txpss7LvhLWd+hxEt8vzwAihpBq3UMThcQe5/FKgPCy2j6uaWYfudqvMTGegMqekGUYJnVVJZPv4xWI8aJGEDLn8EnL5JWWoJutPJ7QTKnMw/DCb5QfRPbKlOHFA30P1R+mAdhvKB8+805jXdvH2TzXTCSPJK7vobjXYUSWzoQsF7YRSOMMPzbA4MywRfLQ7dHR6ZVrYq6s/GYwH9l7ZhVsoxkr0inP5qKTy7USntLfz1mm2a8ZnS1ZmSuPJaMoz6yhPxEmi8CCVmsg6GbehpEjV+vj+cBxQbVzvq/LY/LRT/C4mkTklzUiM0Hljynk+12T/VgiN8iPmDbbj3LtZ2XdMZe2tKTSqIslT66qpN9u1qU0SJpHZUM1IZNMCEF4FpZUfBJWyxWXlQDAWjbJ9RzesK5QvwoXFkGEZJR5e2YVXdnFxejU1Adjbeeu4haLfl42hb43QuLaMJgNhxPIqlsWdAHB43MHhcccaqZkN1QwrU0/ZRi9VW75KSvc12zUm2j+6FraAjIfJxQ08rBA6rzOIak9TgaQ26j+tP2JP64+Y7Jg/r3r91v6VxbkvSp86XonYUFPlB3JMMpOiclq6kTklzbC+cmS7VWbidsRZ8poqu8wvoEhim6I1hYrJj7DyxizDM2p8ufAlEEJYeQKYDq1ki8Nk4DfSRgFfV1rIjP3XhlQQqsPWiRVNr+wqhzeVY0wMf+tOqdmuMQynz5OTiTvXppnSi61nUzUr2fCOWt6eFYko9MXWM+U1fsoZB5uVfYe3o7cVB/k2OpHYpoWo9XlAbhIo/IpqLmyFUamwoXcJ1m1o1G0tYYqKM3WNEnrphHWF2t4qSDC9LpRgjVDKvs/jCPjZFv94oaizKhukZjZUM6wRGmdxQbNdY2GhFT1IK+lnNMmQOoXSfkyZraWEyixk8svBNX1VKVKx8UvEeDKKbWtV608D6bxd84pObKGDCt3B9aYu2bWwECjKxMGGmUjdkF90pI7QWXOUUcvJppE6QueB6UxSFKTSKcmgSvuJdjXp5zDfKYWmAQtBKA1fWmk3K2w8HGthhjyQ/HCOgoVQ6CIhI1QzFoZQ1XCPY1fv5JLwWaAiIqlYMwwLQahOLORTcWwibZ7/q1OoaWSEasb/d0Q56jqG5tQAAAAASUVORK5CYII=",
      "color_round_pot": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAC5klEQVR4nO2aMYsUQRCFa9XsBP+EoOHBwSUbaXy5YiaYmJmJIIggHJeZXSKYieYXa2Syx8GFCv4JwQtlDZYnTO20PTP7uqtH3pfN9MzOUHxbXV09i7WtTfC4Fv0C/xsKKBkFlIwCSkYBJaOAklFAySigZBRQMgooGQWUjAJKRgElo4CSUUDJKKBkFFAyN6JfwHP8/mFnC+HF44+LqHeZggwls2hlT8mb+XX1zczMlod3zWw+pspQMs3lUJiZOm4dGUqmmRwKjp7u977Q2enlqBwaVS3IUDLNGZoC5uZM9YajSgClTZWhZKrN8rncmBrf9feBcuhMqWYoctnYujJ3Xza3no563M7IUDLVV0o54/ysDGCgry+Xtrn++HBzPnrNL0PJhNWhflb2OdDnxtws3kpXSoaSCes25YzcypmrzXVDqwWfa4FWSjMjzNAtg1b946nO/Vb96epNf18tZCiZ6ob+na2dkTDpyPrH/f2p2d/nZpg6tp86FRlKpnod6nNjCp/7vGm5urSWkR4ZSiZspZTa80nlxKH90igzgQwl08yeUs7Mqce1kaFkqhu6694RSK2AfC6u3YWSoWTohqa6PLkVC4zaP7gz6DmXF987xzDx6vf6n+PqNs2MYmv5obubvt+59TufL8zMbHn/oHO8d+tm7/Oufv7qnMd1tb7ik6Fkwvuhvm+ZMg1mAj+eAtd9+fBDs/wcKVaH5vqUua7TUAM9z56/MjOztyeve8dLmypDyRTLoVFraZiZM7UUMpRM9bX8y3cPOg/cu74ROTW7TwWGApiKevbNk09F/kEylEw1Q72ZwNeXbGDq+flZ7zjbVBlKJmylVNpM4Gd55NBSyFAyYYb67lGt55VGhpKpXofee3S7iW3WUmt6GUpGASWjgJIJ+3IkKpeqHzozwr9tqmWq9pRmSrihAN2o1D781ONSfc8UMpRMM4aCVN90LLXNBDKUTHOGgqmmRpkJZCiZ5gxVDhUd/gBZCn7UHV0aDwAAAABJRU5ErkJggg==",
      "color_vine_pot": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAADzElEQVR4nO2bP2gUQRTG3xkViw1phWAhShqPELD0SFDSHJfiwEKwvuYgBKurLK2uOiRwzdWChWChpAlKwlkKcihCUAQlYCuxCEpYi/VtZjczd7vwbt6by/tVy2b2T7773ryZN7OVGGIIkVZ3LX3xQWevwvkuJhe4X2DWCFJQ053SuMj5cJcw1fkIHrVfiwnjMgTpUMlUOJLSpJAddPYqvX4jBoCMU23XSUpIAAyCusR0CdPrN2IUVWpmN9GQJ8abQ23O/Pntl7Xtq/6H1H0Y+gAAfz4l7TvbQ5HuBGDqQzfaK2MfevX6QnpcnY/g2t/k+OuBfEE15Inx7tBx7jSdiSx9P4EbS8l5dOj+ye9MG7OL4IZ1YA+QFcPWz3a2h5XuZi0GgFTY/c9ZQfFHkiCshjwxLEnJhWuc+eJpkunvb40f5Oev40AdSoxIQSe5zOVO17jWJ6JC3gWGPLJznE1K5g/APd8X6dCQYR822ci7rA4RAJyOQweOmZKEwrMYQceJgULiOLTotRwZX0OeGHaHFik240ypCNzj0CCyPILCmtWmXr8R744Oz7TlmoZqyBMj0qFmN1Cdj6yFZSw829yZx6db2QU1F+Ncg3Ic2GO2v3xrIbN45yoJcoS9hjwx3rN83oWDdpKVe/1GDEfF7pHfBCGhDoqoQ4lhH4em/d/IvgQCYJ8pmauhH49OiyXnZhzqSjhmQjEFtQmDyenHJbk7SjTkifEe8qZzJq3PI6kDj//fYyvrPryn6dRWdy3mcKk3QYv8c7Y2ZUpykwrNPtCQJ4Z1pmSGfH4sKSnRlIF96unCFLR+JVux171N5wixDjXJb8UxNzxIIwhBEdsOEmloyBPDPpcvAyYlyahDiQnCobbFOakEkZTySyCShdWQJ0YFJSaIPnTS3iZJqEOJCSIpISHMlIII+XSz2AHzixRAQ56YIByKhJCUxPeh+Q8WEKn9qIY8MSId2t2sxfiB7OpcdOZjWfPc6lwkaiqqDiVGjEM32ivx+vIiACSbaG3HiOvvu6ND9p147ILiUvL68mK6G9l1jBRpq3vsZwR2hz4ePJjKCzxpPWdxKKugdx/enOrD3z77onvsQ0cFJYYl5G395rs379PjO/duW8+buNqY5xGf/ak6lBgx1Sabs8adL9vGFzPn0GatDs1ane35MycoNyooMSooMWKSEgXNWh1eDndY34F16jmteTzCMZ/XkCdGBSWGVdBphiRX+U4dSoyoLF+0QFKmMOIb9oo9QlVs5igqm2jIEyNGUApncbsTQFDIm5QNfwlCImIcOiv8A3kc1PsQbKbOAAAAAElFTkSuQmCC",
      "color_zigzag_pot": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAADCklEQVR4nO2cPWsVQRiFz5X8Cu00YLTyAwIxlbbaiIViIQQEsdFKUBALERSstBFBCFiIFmKjrWIRhYAflSZg0pkfYbMW4Sh3cof9yNmZ2ct5msve3QvL8HBm3nd276hCBaNjT+4bmDY8oGI8oGI8oGI8oGI8oGI8oGI8oGI8oGJmct9AU958ulsBwNr6j7Hv5w4eBgCcPXFnlP6udmJDxRRv6P3lC9vNhvXJ50Njc2NDxYxK7TYxM0lbE3Nlqw0VkzxDY7P1raWXI6A+M5uSK1ttqJhkGfrPvMTQ/FTYUDG9ZWgsK6cdGypGbqhqlo6xsro2drw4P9foulTYUDGyWb5rZROa9PbJ94mz8uvHpysA2NzYAgDcePStiO5SiA0VI8vQOiNpIg18eP1oBQBLh/YBAM5dezdoM4kNFZO920RT9x/YC+C/qanM5KpE1Z2yoWKyG0pCU0ksW9vStnLraqwNFVOMoURlqqqX0NZUGyqmOEPJbk1V91+b9lVtqJhdG9r3Ex2qTOW6dvnnbwDxLhUJK7um2FAxnQ1Nta4jNJWElVUIjQxh5UU+/tm+jMZ2NZPYUDGNDVXvEXXdjYxlah2pulU2VEzjfiizL9f+elvCrEzVR7WhYjrP8meuHqmA/tZzIXXZmcvIEBsqprdaXlXhxNafpLS9JhsqpvduU51hJDS3aWaWYiaxoWKy9UNjBtK8oZlJbKiY7B37prV56WYSGyomu6Gkrn9ZupnEhoopZkA3N7Z21ONDpJgBnRaKyVBStz4tPUttqJji35cnNJYGl2qqDRWTzdArC8cmhvdscBzW9vyM/Z48/fzVHftpINksX2dU36Qy1oaK6d3Qkxdni1rofnjxy0+ODIlkGZrb1L7NJDZUTPJa/vaz8xUArLz/Mvb94qnjY8fh+ZC663n+3uVX/s+RIZMtQ5saFqOt4V0z9NKD+QoAnt9c9VsgOfAsL8aGikk+y6c2NZWZxIaKyban1Lepqc0kNlRM9l1PtalqM/l+lt+Xz0R2Qwlr/K6krtlj2FAxfwE9D5atbizV+AAAAABJRU5ErkJggg==",
      "cup_plant": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAChklEQVR4nO3csUsbYRjH8YtIkeIU4lIpLShCCV1crkvtJtISnQUdHG3+AfEPKF06Vv+AFjq3YpFutotZupQ4BAVFBEGJQzuIQ+LgIj4PuTfn93Kx/D7jw+W9y4+XPLn3vaTQjtqRcAbyvoD/jQKFKVCYAoUN5n0BoeInI1j3rB2eFqixbtMMhSlQmAKFKVAY0pTu0jC8BuGN93BtKe0pjPitHZ9qVJqhMAUKU6Cwrj9Dvc+30Y2F1BcQV7gv7P1AMxSmQGEKFKZAYQoUlvvynfcN4ej7X1P796eZONbA+tegc2r57h5RoDAFCit02pf37oouyuOpT1asvjQ177Px8mfd1B5MlRPH917nGarvmZpWm/qUAoUpUJgChWX2xd5rIs2Pv4KO8ww/LyaOFaq1PGdq8TqzLaIZClOgMAUKU6CwrpuSd5fhaTnNZuz9i7CTvLbHnR8lvyy0wWVJMxSmQGEKFKZAYR2bUuidAvl0cRRF0XHls6nd3ipJ3hC51uttEc1QmAKFKVCYAoX1dF9+f2XH1Ly7m9LQcKbXoX35e0SBwhQoTIHCkEfCi04Tmd9tmNqHbk/WwaP9E1M7cxpc9dUzU4u32Z8B3aQZClOgMAUKU6Cwjk/febymtPnjnTlucdbW5uPHpvalFrBZ5Agd69O3VVN7M21r3nsoTUyaWvx0xtRuNirNUJgChSlQmAKFIU2pdrBljjtr/E5/VaDQxuLx3peaUo8pUJgChSlQWGZ7Sl4z6GfenVIamqEwBQpToDAFCsv9Dwj6hbek59GeUo8pUJgChSlQWNfLd57QJb08JC230TRDYQoUpkBhChSGNCUP/dultLJsQB7NUJgChSlQmAKFXQGoCJtsjC94IQAAAABJRU5ErkJggg==",
      "monstera": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAFnElEQVR4nO2dPWhTURTHT0TERbA4BIqiSAQn62IRF8cKpXQRP4qjU5XipENKpMWCo8QPEJzj0kWiQzZdpCiCdRISRBGEDKLgVofnEM/LeS/nfr133s1ruL/pNe/l3eT0f77uvUkqEUTgm+rSgnbQfqtd8fVapKn4NuhWbzsx4GJjVXmtyrCmf8iL9XtwtjYzln/KnnEMOsmIKrTZXTbebOPu98TfL9bvAYBaqWmVUnXic9PQe/kOH3slbpLFkAi+eWoczricIXXhYlwElxcmt0Jt1GkDVRtVYJzEGsNzZVQmIuLy0nBhoMxuTgkuL0xhCp3uTKUe4ZOSjsXG6q5RJhIUKkzmOpRLRlSVP+Z+Jc6pyiaKqq60Ia3gcbWvuV1eZ8TkNbxBTfVn+jrVNbb3KZrg8sJkVigqU6VKHUWoKV3HVmHQWfl2/aBQYZwVauqMRsul/yp+Ozj20enQcgtahQ41gkgdqkpM+Ph0Zwrqa4PHfCUMHKcPbS/jIcHlhcmdlG68/QRYEtXXjiTOo1o37n6PXV6FbQ1qm9Aenzs1OPDs8s6F/eajegQAcPjCpfgx7o0dmK3Cn3f9+G9VHWlbX3KzUbrn0X/uyokn3jJ9cHlhnBWKWZ62klRFNssS9HmmJKVTsE6p6PKqOrko1TobVLfiKNVGulzLjfn43KnYkLrWuAijBpcXRqQOdW0lJWtReq84EXWG57m6GMHwJalUJ5evLi1EuvLGdkIY37hqSdkEd2/as6u6uenO1P8yT03e3j+4vDBOCt3qbUdcHemSwWl9mK4UdJlctSqqUhRVKZ0Zs5nopmO4bumxiqFxZm+MDmhDfe3I8E3BMKb1W+2KaZ8SR9yna9wT4+Lmo3pkO8XI5QLXuYDg8sI4Z3mTCyI0Qb2LnibuQbMqqqw2e91aqS6J4+LNjYppylGXSGkitnF/bQxNu6OpPKJxkMZKiq5EqT0YGBXnAFgXtDSmKpRwocqlCzONH1xeGKVCaUbnenWb7YecSrJuonVx89qD6xGd6aKYZq8QU/Ohej0jMZRmdNuem7u5ykDVpYXIZPQsYLgAAOjdeqasHqhI8Jh7zGT4KiTfBxJcXhhllrddTMvSquEWRZf7owJX5vclzjdf7QDAQJUur8EUvmw3AqcJChXGqQ7tt9oVXKNRdRBSMRGhsRFBVQIQxd5KXiMVp9Mx1KTShEFpEUtdYlwfUQEY1qRY1zZf7cD9vdX4PLayze5ypKpxlWEJF/CWIA5BpsbFlKiDywuTqEPTs0muCcfGtVzWnChUoTQxcUsc0ksbLvV0UKgwyqSUd+baNLPPXa9TKSailfl9ifnNLLv/XHGxRcKgZ2szFQzQWXFZpaRwS9DcPeiOFG5jGoA+QRVNcHlhRlw+j6vn3arILa9ce/kQAEi92Uk+h3N5lXJ9IPqxGumtiouN1Ti7czumf8z9YrO8j7iqIri8MKIKzbropgOTi+pjPNxGhnEqVPwbHfIuPVAOzFZHZpGa3eXIZLjpzhRcvLkRsvwk4EWh6Zlw27nGKx+62rFe/90fH29/+ViKL34R//Asll3pmSsO1dSYiyGRmeOnozIYNbi8MIV9vLvfale21ret4wltPZ/PXx45z6kSAODgoeHcKHxxfJEFUOj3Np0/MxcBAHw+kVwHUoWCk90dyMOb953g8pNGMKgwXgxq48p53b0sBIUK4+1rhqgCuSJ/UvBi0Nqxo/Fx7+u3hHEnxdWR4PLCjNWgd67eHufwhRAUKkwwqDATY9DfP/kdy76ZGIOWBe8GpSXUJBIUKkwwqDBeDNr7+o09luD3z35pEhJAUKg43iZHpJVZVna1Qsvk6siuNmgZKeXXrpsoozIRL79Wg6ufEqiMWYZNDgDB5cXx9ntKeVXKKbMsqqR4/4EqADfj7hZDIsHlhfkH4OIm31JRWG8AAAAASUVORK5CYII=",
      "spindly": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAH0klEQVR4nO1bXUwUVxT+rjYtBpYKlUIQaWAbFw2FpErTQAI+mJaihPjQxBhDGtIQG0PSN5pGnzSmPtOmlRrSbIxp4oPZUAg2PqDJmthVEy1VIV2JFDYLVFFWIi/t6cNwZ+/cnVkWnJ+7dL+NcXbu3Znh23POd849dxmBsBHAgrNEnaXM6+d4zesHWA/6x+d1K+gOlDAAqH7zcwCDnj0TxyavH2CjIesslAVnKVyUb3ivgqtzZJWF9o/PU7g1H42T29GY50Njng/h1nxDCAA0ksXPyONOIussFACwaxF4UKgdVyVPcyIpsBMsOEHUWcp4jHULLNtUngVnKdyadPmmkSVQZynzh9qpr+EuAODA1Qi8CgNZ5fLZgKwjlDpL2djCS/B/Wrqkoa18irWVTzHxHAvOkhhTnUbWubwZ/KF26q0Z0N+ffdiFaMcgA4wC5UYYyCpR4uQM7W9AW/mUTs6j5+dRW7QF4nsAGI5VEgnzXHlGNyy0f3ye7FJbFpwl0aV7awZQW7QFjXk+XflvVM1gbOEl3FZ4IAtjqPKgLHydG58j8Tg8lyC6WUi0CKJFUHguQeIcN18bQpSsclMvnsVRl+ciIpd+mZaDw7FKyzniNeRUysva3hGVl/M+URzExQ29VDQhwB9qp7409xCv6Q+1U5/vrkH5vUJOlOyG00G6OnSQuHjoArIIopuFFJ5LWApIdeggDcV2rCosmc5z6+W4hUY7Bpk/1G6MhQ8KtRWjDQhHVN6sRcFJffT8PLgiN40sAUjGUBacpaH9DQCAnkg9AKCvwTw28utZjXsF20XJakWd19b+UDuNLWh1d7LiGdTmBXaCXZ2QxlIhLtWpRCaQEyX7YWdANoiOIDznxudoKLZDFw8uVNWhg8SPCQQE4wZx4ePyZ1USIfnlzGoTb0/sWgSWtUMeExGrpGj5FOsfn6deaK4/HKuktvIpJuejsqBxV1fNzUXYLkqrlYH+UDuJwmQ2R4RIqKpxU4RrKi+OpVtuM1NvVRXdDDlRshmOxNCMFnbF5H45eVpMr7ASW/lYT6QebTY/q+1wWvVk5ebneNkZnksQgnGDkvOXrOiqKzzBKZWXIG+Xoc5SJsZZra9er71fWbJTPVZawXFCrdRbDgsGVwc0YnmqJaAnUg85FKiEnCjZDOXayCmWKo2Znc8EPMR0B0qYePwqz2oG5QjlkNVeHzAJA+nAuwJil4ACzrVIsqJJZ2aVmVRNvIgAoBcSvIgA/mcWKoJbK8e63J7nvcvG08M2C1xOlGyGK4SuZQexuFtuvTuP+ee7AyWsaWQJTSNLuFE1gxvLCTSNLKE7UMK6AyVsOFZJ04nb67mFJVxxebNYZbY3nq/aa8cTaxYPsx3MvKUytqARR52ljPf7eyL1iHbYG0ddi6FiqsL/cB4LeYykzlLGghMEaC2Q4djdNcW3ZG9KI9MqPvK1Wb5Lz054qvKiuMjCw8fNluxW6ynx8enEbVT49lje/8DVCAB7943mRMlmuOby8rYbsQVy9mGX6Wf0yijDBRNxIVpz6y4AmnvzHc4Vvj36dZzwTdcIFd1KbjWni2WGcjNNziiHAb5uyr9InuA3jUQcDXKuJ/b94/MULso3tEDCrTPr3uWcrmXSWzOgl5z8fvxewEarlExW7P2hdjITp5S6XqjnRasUyQWA6YTJ/aRKyW7kRMlmeJI2pWs1y7mpDNkKAeM+KMAoXvpqk7CfyskNuZ64vNwCEZP41ZJteU20J1KfQqRYhYlZhfjeKSizfMdVmlvbWiyUE8lLSicS9ozhZYcQwTiJXVF5H5PZS/XOZ06UbIZnaZPZD1ozTeJVhmeEyhvIrGKmiGzYfadEC+RVupnpIP5K2a3ffSpBKGDRN1px+0x235lte4x6YMk5UbIZylioDMPS3Sq9eHGlCfB2X5SyhHL0WJApu7gqQqU8oYCxKgLUskgZShNqpv6qp045UbIZShOabk+TqlCaUCuo6u6AIjGU7lwxr5L+Sj31SfxH6/krYO9/7Bnhrq2HpiOB7l8DABy/dNlw/teud1PmfjTwp+k1vvv0kH7MdreYznGD6Kx0eZXhioXSnSvErdAKxy9dRm3VVhT78gAAJ/YW4PStFzixtwAdFyb1eaGjVTh96wWu34sDAJrryhCdfoyZp28YrNQMbHeL41bqOKGczMi1syljP83t1I9rq7ZiW0ECo7//AwDY8vpm+Lf7UOzLw4m9BQCARx2/4OLJfYhOP4a/4h0AwJFTo/j2yw9R7MvTSQaAz96eSLlfQ0uv46Q6Tui/F74mMab99n2bTmRzXRkA4Pq9OJrrynDk1CiOddQA0Agem3xmmMfnAsC+9zYDAP5+4cPY5DP8EHqof7a5rkyfx4n94IthAFq83nT0THYTarihhWD8fPkbXL8XR23VVgDAtoIEDp/+A8c6anRCRWs8cmoUAHDx5D79C+E4fOirlOuLIcdJQnOiZDPccfkyPygeTf8gFpa7HlgJIH8OJy3Uve2MZX7jieIK/ZDuX7MkYd33290CPJ229ZqZQIlKyWCdb23X/n8ykzyWIY49mXH24daIXAy1GTlCbYbjhG46eoatJkhuwWlBAnIWajtcIZRbqcFSnVZg6fpuWCfgosrzP4ZXTqzMn/yjhRTKFqxcV/wC3SATyLm87fBsw61c4zsBt6xSxH9/GISHZDIbTAAAAABJRU5ErkJggg==",
      "sprout_pot": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAAB9UlEQVR4nO3boUsDURzA8W0aDIIgiKCI2WBeEfQfGGZh0SL+PWJZHJhFsAuWZYNZhmEIFg0Wncl0vzf2uO/tjvn9xAvvnl8ee77brT1tTVvidOqewLIxKMygMIPCDAozKMygsFVikO7+Vql/Zkcvb+0670/M4Y8rFGZQmEFhBoVlbUqpD//du36pSXR7xXFTm0Q0h7L3z53DLK5QmEFhBoUZFGZQWDv1FUhVu+m8XnvD8HoT5jBr93eFwgwKMyjMoLCso+f4/iO83rm+LTWJn4vT4pgZcyh7/9w5zOIKhRkUZlCYQWFZJ6WUKr5kizaJVivegIgv2Ki/1xUKMyjMoDCDwgwKSx49c3ZO4lWYMnwVZ4kZFGZQmEFhyKs4m2vrhWtn3b3CtZvROBz3/eszZxpz3T93DtHf5qs4DWBQmEFhBoUZFJZ8wBxJ7fKXxwfYhOpy9fBcuOYu3wAGhRkUZlAY8tPE6AP9v3KFwgwKMyjMoDCDwpBdfrh9RAxTq/7kERnHFQozKMygMIPCsp6HpkTPSc+/D0uPW4XBylN43VdxGsqgMIPCDAozKAw5ekZOdjaqGrqUwaTa8V2hMIPCDAozKAw5ekai4+iin5tGzzipI2aKKxRmUJhBYQaFGRRW2S4fWfRvQqve0SOuUJhBYQaFGRT2C4Kbfu9A836YAAAAAElFTkSuQmCC",
      "wide_planter": "data:image/png;base64,iVBORw0KGgoAAAANSUhEUgAAAFQAAABUCAYAAAAcaxDBAAACrklEQVR4nO2aMU8UQRTHZxELjI1GSzksLSCxwKvBhlhIQmNjY4lfwM/gF5DSxsbGBAtjA9SEDgpLPC1JsDFYEDy7zcy727c7t/+7E/j9qt3M3DD88ubl7cwU/dAPoGNm2hO4aiBUDELFIFQMQsUgVAxCxSBUDELFIFQMQsUgVAxCxSBUDELFIFQMQsUgVAxCxSBUDELFIFQMQsUgVAxCxcxOewKWbud+5VWW/d5JMcm5jAIRKgahYhAqZmw51MuFHvvfv1aPuTDamCFMLv8SoWIQKgahYoo2N5i9PHnr3avG4+w9e1E+9799ruxXPHqevK98+dj4b5y9fl/ZpsyvRKgYhIrJWvJ2iccljrf84iU9jI2jD+Xzp8WXjfrV9c2ZU3dhLWlrkwKIUDEIFYNQMW4O9XJmCGmJs3r8J2lrWgqFkJZDNk/G2JyZM67Np7sP54b2C6FdTiVCxSBUzNjKpjsPzsvnuvJmXGVT3P/Xz5tJG2XTJQGhYhAqJqts8naQvM9LrxQKIc2FObtNOeNavM9SuzNF2TRFECoGoWKSHFp3Uvl3cz15P3izWT632WlvWrPanOnVljlzWn67lbTNbG1X/q4unxKhYhAqpnjSuVcu86edpaRxp3eYvNslf3vxbvnslU11h2m/j06Hjun1q+ubMyc7rl3ysRfrxEKEikGoGISKSS6LLc3fSBp3ev6P49yzEqrzpM1RTcds21c1p9hLnRMiVAxCxSBUjHvhdqAuNfVZXJfm5KRJ0XROXt2ZCxEqBqFi3CVvy6gQ/BRwWbFLfPD/bg4RKgahYhAqJsmhhz8ukkabSwbfH49pWv8X1osHESoGoWJm40OnbrCHdKN/MVwl4l16DukmDELFIFRM5qfn9aRulz6GCBWDUDEIFZN14fa6woXbKYJQMf8A/hPoev536O8AAAAASUVORK5CYII=",
    };
    // TREEBEARD_ART_CATALOG_END

    // Dry/wet thresholds are in the oscillator sensor's raw units. The probe firmware
    // now inverts its raw frequency reading (higher = wetter, matching the field name -
    // see MOISTURE_INVERT_CEILING in MSV2_Moisture_BLE_Sleep.ino), so dry < wet again,
    // same ordering as the original pre-oscillator scale, just different absolute
    // numbers. Provisional until per-species soil calibration data replaces these.
    const presets = {
      custom: { label: "Custom", dry: null, wet: null },
      herb: { label: "Herbs", dry: 120, wet: 175 },
      tropical: { label: "Tropical", dry: 125, wet: 180 },
      succulent: { label: "Succulent", dry: 110, wet: 155 },
      fern: { label: "Fern", dry: 135, wet: 190 },
      dryHouseplant: { label: "Dry houseplant", dry: 115, wet: 170 }
    };
    const temperatureCompensationOptions = [
      ["learning", "Learn only — keep readings unchanged"],
      ["active", "Apply after two daily checks"],
      ["off", "Off"]
    ];
    let config = null;
    let readings = {};
    let wifiInfo = null;
    let claimInfo = null;
    let soundInfo = null;
    let shareToken = null;
    const MAX_PLANTS = 16;
    // History reads go straight from this browser to Supabase (see loadHistory below)
    // using a self-minted household share token, the same model web/plant-dashboard
    // already uses - not the receiver's own private cloudApiToken, which never leaves
    // the device.
    const SHARE_API_BASE = "https://lyemomfpzkawqecpfufm.supabase.co/functions/v1/plant-dashboard";

    const $ = (id) => document.getElementById(id);
    // 0-100 is exactly the historical dry-to-wet range, same as it has always been - 0 at
    // the driest ever learned, 100 at the wettest. Unlike the old version, this does NOT
    // clamp below zero: a reading drier than anything on record keeps counting down as a
    // negative number instead of pinning at 0 forever, so "how much drier than ever before"
    // stays visible. Still clamped at 100 on top - "more than fully watered" isn't
    // meaningful. Mirrors moisturePercent() in Treebeard_ESP32_Display_Runtime.ino exactly.
    const pct = (value, dry, wet) => {
      if (value == null || wet === dry) return null;
      return Math.min(100, Math.round((value - dry) * 100 / (wet - dry)));
    };
    const batteryFillClass = (p) => p == null ? "muted" : p < 25 ? "danger" : p < 50 ? "warn" : "";
    // 0 is the watering-line inflection point - literally the driest this sensor has ever
    // recorded (pct()'s own zero), not a padded-above-dry cue. 0-100 (the entire learned
    // dry-to-wet range) is normal, unchanged from how it has always displayed. Crossing
    // below 0 means "drier than ever observed", which is why color/alerts only escalate
    // there: MOISTURE_DANGER_PCT is the overdue boundary - red and actually flashing (see
    // .fill.danger's animation), not just a warning. MOISTURE_BAR_NEGATIVE_WIDTH_PCT is a
    // display-layout constant, not an alert threshold - see barPercent() below. Mirrors the
    // physical display's waterVerdict()/slotNeedsBlink()/moistureBarPercent() exactly - see
    // tests/verify_moisture_alert_thresholds.mjs.
    const MOISTURE_WATER_LINE_PCT = 0;
    const MOISTURE_DANGER_PCT = -21;
    const MOISTURE_BAR_NEGATIVE_WIDTH_PCT = 30;
    const moistureFillClass = (p) => p == null ? "muted" : p <= MOISTURE_DANGER_PCT ? "danger" : p < MOISTURE_WATER_LINE_PCT ? "warn" : "";
    // The bar can't render negative width, so 0-100 (pct()'s unchanged dry-to-wet range)
    // occupies the right (100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT)% of the bar's width; the
    // left MOISTURE_BAR_NEGATIVE_WIDTH_PCT% is a fixed, finite strip for the open-ended
    // negative range to render into before the bar goes fully empty ("goes off the end of
    // the bar and can't be displayed anymore") - the number itself (pct()) stays unclamped.
    // Mirrors moistureBarPercent() in CardUi.h exactly.
    const barPercent = (p) => {
      if (p == null) return 0;
      const positiveSpan = 100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT;
      return Math.max(0, Math.min(100, MOISTURE_BAR_NEGATIVE_WIDTH_PCT + (p * positiveSpan) / 100));
    };
    const labelFor = (pairs, value) => (pairs.find((p) => p[0] === value) || [value, value])[1];
    const artSrc = (value) => artImages[value] || artImages.sprout_pot;
    const artPreview = (value, className = "") => `<img class="${className}" src="${artSrc(value)}" alt="">`;

    // Every tab shows and hides one section. "bench" has no button in the tab bar: it opens from Diagnostics.
    const VIEWS = ["status", "history", "setup", "diagnostics", "bench"];
    function setTab(name) {
      for (const view of VIEWS) {
        $(view + "View").classList.toggle("hidden", view !== name);
        const current = view === name || (name === "bench" && view === "diagnostics");
        $(view + "Tab").classList.toggle("active", current);
        if (current) $(view + "Tab").setAttribute("aria-current", "page");
        else $(view + "Tab").removeAttribute("aria-current");
      }
      // Bench polls at 2Hz, which is far faster than loadReadings()' 3s cadence. Start it only
      // while the tab is actually visible and stop it on the way out - the receiver serves this
      // from the same single-threaded loop that drives the display and the cloud uploader, so an
      // always-on 2Hz poll would be a permanent tax for a tab nobody is looking at.
      if (name === "bench") startBenchPolling();
      else stopBenchPolling();
    }

    // What a tap on a tab does. The name goes in the address so a refresh returns to the same page.
    function openTab(name) {
      setTab(name);
      window.scrollTo(0, 0);
      try { window.history.replaceState(null, "", "#" + name); } catch (err) { /* only the refresh convenience is lost */ }
      if (name === "history") loadHistory();
      if (name === "diagnostics") loadReceiver();
    }

    // Writes markup only when it changed. The status cards are rebuilt on every 3 s poll; replacing identical markup
    // would restart the overdue flash, drop keyboard focus and clear a text selection each time.
    function setHtml(element, html) {
      if (element.lastHtml === html) return;
      element.lastHtml = html;
      element.innerHTML = html;
    }

    // ================================================================ Bench tab =====
    //
    // MSV3 bring-up probes, read from /bench-data. See the #benchView comment for why this data
    // source is kept strictly separate from /data and the `readings` map.
    //
    // Everything presentational lives here rather than in firmware: digit grouping, the demo
    // baseline/delta, age formatting. The firmware serves raw observables and holds no per-viewer
    // UI state, so two people can have different baselines set at the same time.
    const BENCH_POLL_MS = 500;
    let benchTimer = null;
    let benchSelected = null;
    let benchSending = false;
    let benchFailures = 0;
    // Demo baselines, keyed by sensor id. Deliberately browser-only and lost on reload: "Zero" is
    // a presentation aid, not a measurement, and must never look like one.
    const benchBaselines = {};

    function startBenchPolling() {
      if (benchTimer !== null) return;
      loadBench();
      benchTimer = setInterval(loadBench, BENCH_POLL_MS);
    }

    function stopBenchPolling() {
      if (benchTimer === null) return;
      clearInterval(benchTimer);
      benchTimer = null;
    }

    const benchGroup = (n) => Number(n).toLocaleString("en-US");

    function benchAge(ms) {
      if (ms < 1000) return "now";
      if (ms < 60000) return Math.round(ms / 1000) + "s";
      return Math.round(ms / 60000) + "m";
    }

    const benchStat = (label, value) =>
      `<div class="bench-stat"><b>${value}</b><span>${label}</span></div>`;

    function renderBench(data) {
      const probes = data.probes || [];
      const list = $("benchList");

      if (!probes.length) {
        list.innerHTML =
          '<section class="panel"><div class="notice">No bring-up probe is advertising. ' +
          'Connect one over USB and enter <code>bench on</code> on its serial console.</div></section>';
        return;
      }

      // Default selection: the freshest live probe, else the freshest of any kind. Recomputed
      // whenever the current selection leaves the air so the tab never sits on a dead card.
      if (benchSelected === null || !probes.some((p) => p.sensorId === benchSelected)) {
        benchSelected = probes.slice().sort((a, b) => {
          if (a.liveMode !== b.liveMode) return a.liveMode ? -1 : 1;
          return a.ageMs - b.ageMs;
        })[0].sensorId;
      }

      list.innerHTML = probes.map((p) => {
        const dot = p.liveMode && p.fresh
          ? "bench-dot live"
          : (p.fresh ? "bench-dot" : "bench-dot stale");

        // readingValid false means the probe advertised a placeholder, not a measurement, and the
        // firmware omits fdcCounts entirely in that case. Never render 0 as a count.
        const count = p.readingValid
          ? `<div class="bench-count">${benchGroup(p.fdcCounts)}</div>`
          : '<div class="bench-count novalue">-- no reading</div>';

        let delta = '<div class="bench-delta">&nbsp;</div>';
        const base = benchBaselines[p.sensorId];
        if (p.readingValid && base !== undefined) {
          const d = p.fdcCounts - base.counts;
          // A delta across a mux change compares two different measurements. Say so rather than
          // presenting it as a moisture swing.
          const muxNote = (base.muxCode !== undefined && p.muxCode !== undefined &&
                           base.muxCode !== p.muxCode) ? " (mux changed)" : "";
          const sign = d < 0 ? "−" : "+";
          delta = `<div class="bench-delta${d < 0 ? " neg" : ""}">${sign}${benchGroup(Math.abs(d))}${muxNote}</div>`;
        }

        const tempText = p.boardTempC === undefined ? "--" : `${p.boardTempC.toFixed(2)} °C`;
        const statusText = p.fdcStatus === undefined
          ? "?"
          : "0x" + p.fdcStatus.toString(16).toUpperCase().padStart(4, "0");
        const stats =
          benchStat("battery", `${benchGroup(p.batteryMv)} mV${p.charging ? " ⚡" : ""}`) +
          benchStat("board temp", tempText) +
          benchStat("mux", p.muxCode === undefined ? "?" : String(p.muxCode)) +
          benchStat("fdc status", statusText) +
          benchStat("rssi", `${p.rssi} dBm`) +
          benchStat("wake", benchGroup(p.wake)) +
          benchStat("packets", benchGroup(p.received)) +
          benchStat("last seen", benchAge(p.ageMs));

        const badges =
          `<span class="bench-badge">${p.liveMode ? "LIVE" : "idle"}</span>` +
          (p.otaPowerOk ? '<span class="bench-badge">OTA gate open</span>' : "") +
          (p.formatVersion === 0 ? '<span class="bench-badge">old firmware</span>' : "");

        const actions =
          `<button type="button" class="ghost" data-act="zero"${p.readingValid ? "" : " disabled"}>Zero</button>` +
          `<button type="button" class="ghost" data-act="clear"${base === undefined ? " disabled" : ""}>Clear</button>` +
          `<button type="button" data-act="identify"${benchSending ? " disabled" : ""}>${benchSending ? "Sending..." : "Identify LED"}</button>`;

        return `<section class="panel bench-card" data-id="${p.sensorId}">` +
          `<div class="bench-top"><div class="bench-id"><span class="${dot}"></span>Probe #${p.sensorId}${badges}</div></div>` +
          count + delta +
          `<div class="bench-stats">${stats}</div>` +
          `<div class="bench-actions">${actions}</div>` +
        `</section>`;
      }).join("");
    }

    // One delegated listener on a container that is rebuilt twice a second. Per-card listeners
    // would be re-attached on every poll and leak.
    $("benchList").addEventListener("click", (event) => {
      const button = event.target.closest("button");
      const card = event.target.closest(".bench-card");
      if (!card) return;
      const id = parseInt(card.dataset.id, 10);
      benchSelected = id;
      if (!button) { loadBench(); return; }

      const act = button.dataset.act;
      if (act === "clear") { delete benchBaselines[id]; loadBench(); return; }

      if (act === "zero") {
        // Re-fetch rather than scraping the rendered card: a baseline must come from the JSON
        // number, never from a formatted string.
        fetch("/bench-data", { cache: "no-store" })
          .then((r) => r.json())
          .then((d) => {
            const probe = (d.probes || []).find((x) => x.sensorId === id);
            if (probe && probe.readingValid) {
              benchBaselines[id] = { counts: probe.fdcCounts, muxCode: probe.muxCode };
            }
            loadBench();
          })
          .catch(() => {});
        return;
      }

      if (act === "identify") {
        benchSending = true;
        loadBench();
        fetch("/bench-identify", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({ sensorId: id })
        })
          .then((r) => r.json())
          .then((d) => {
            if (!d.ok) {
              $("benchStatus").textContent = "identify failed: " + (d.error || "unknown");
            }
          })
          .catch(() => { $("benchStatus").textContent = "identify request failed"; })
          .finally(() => { benchSending = false; loadBench(); });
      }
    });

    async function loadBench() {
      // Self-contained try/catch for the same reason loadReadings() has one: this runs on an
      // interval with no outer catch, so an unhandled rejection would freeze the status line on
      // a stale message that still looks live.
      try {
        const response = await fetch("/bench-data", { cache: "no-store" });
        if (!response.ok) throw new Error("HTTP " + response.status);
        const data = await response.json();
        benchFailures = 0;
        renderBench(data);
        const n = (data.probes || []).length;
        $("benchStatus").textContent =
          `${n} ${n === 1 ? "probe" : "probes"} on air` +
          (data.identifyBroadcasting ? " · identify on air" : "");
      } catch (error) {
        benchFailures++;
        // One missed poll on a busy receiver is not worth shouting about; a run of them is.
        if (benchFailures >= 3) {
          $("benchStatus").textContent = "Connection lost - retrying...";
        }
      }
    }

    async function getJson(path) {
      const response = await fetch(path, { cache: "no-store" });
      if (!response.ok) throw new Error("HTTP " + response.status);
      return response.json();
    }

    async function postJson(path, body, method = "POST") {
      const response = await fetch(path, {
        method,
        headers: { "Content-Type": "application/json" },
        body: body === undefined ? undefined : JSON.stringify(body)
      });
      if (!response.ok) throw new Error(await parseErrorText(response));
      return response.json().catch(() => ({}));
    }

    async function loadConfig() {
      config = await getJson("/ui");
      config.cards = Array.isArray(config.cards) ? config.cards : [];
      $("appTitle").textContent = config.title || "Plant Monitoring Center";
      $("titleInput").value = config.title || "";
      const open = [...document.querySelectorAll(".plant-edit")].findIndex((item) => item.open);
      renderEditors(open);
      savedConfigText = JSON.stringify(collectConfig());
      updateSaveBar();
      renderStatus();
      renderDiagnostics();
    }

    async function loadReadings() {
      // Self-contained try/catch: this runs on a 3s setInterval with no outer catch, so
      // an unhandled rejection here (WiFi hiccup, receiver reboot) would otherwise leave
      // the header saying "Live" forever when it silently isn't.
      try {
        const data = await getJson("/data");
        readings = {};
        (data.sensors || []).forEach((sensor) => readings[sensor.sensor] = sensor);
        setLive(true);
        renderStatus();
        renderDiagnostics();
        document.querySelectorAll(".plant-edit").forEach(showProbeSettings);
        document.querySelectorAll("[data-reset-status][data-reset-at]").forEach(checkSavedReset);
      } catch (error) {
        setLive(false);
      }
    }

    function setLive(on) {
      $("statusText").textContent = on ? "Live" : "Connection lost. Retrying";
      $("statusText").className = "live " + (on ? "on" : "lost");
    }

    async function loadWifi() {
      wifiInfo = await getJson("/wifi");
      renderWifi();
    }

    // The setup network's name comes from the firmware (AP_SSID, served as /wifi's setupSsid),
    // never a literal here, so renaming it is one line in the sketch. It was MSV2-Display until
    // build rename-pass2-v3 (2026-11-20).
    function setupSsidName() {
      return (wifiInfo && wifiInfo.setupSsid) || "the receiver's setup WiFi";
    }

    // currentNetworkMode() in the sketch: station, reconnecting, local-only or access-point.
    function needsWifiSetup() {
      return wifiInfo?.networkMode === "access-point";
    }

    function renderWifi() {
      if (!wifiInfo) return;
      document.querySelectorAll(".setup-ssid").forEach((el) => { el.textContent = setupSsidName(); });
      const mode = wifiInfo.networkMode || "unknown";
      const connected = wifiInfo.connectedSsid || "";
      const configured = wifiInfo.configuredSsid || "";
      const localOnly = Boolean(wifiInfo.localOnly);
      $("wifiPanel").classList.toggle("first", needsWifiSetup());
      $("wifiSsidInput").value = configured || connected || "";
      $("wifiLocalOnlyInput").checked = localOnly;
      $("wifiStatusText").textContent = mode === "station" ? "Connected to " + (connected || "home WiFi")
        : mode === "reconnecting" ? "Reconnecting to " + (configured || "home WiFi")
        : mode === "local-only" ? "Working without home WiFi" : "Not connected";
      $("wifiHelpText").textContent = localOnly
        ? `The receiver is working on its own. Join ${setupSsidName()} to reach it. To use home WiFi, turn off "Use without home WiFi" and enter the network below.`
        : mode === "station" ? "Change this only to move the receiver to a different network."
        : `${wifiInfo.joinProblem ? wifiInfo.joinProblem + ". " : ""}Enter your home WiFi. It must be a 2.4 GHz network.`;
      updateWifiControls();
    }

    function updateWifiControls() {
      const localOnly = $("wifiLocalOnlyInput").checked;
      $("wifiSsidInput").disabled = localOnly;
      $("wifiPasswordInput").disabled = localOnly;
      if (localOnly) $("wifiPasswordInput").value = "";
    }

    async function loadClaim() {
      claimInfo = await getJson("/claim");
      renderClaim();
    }

    function renderClaim() {
      if (!claimInfo) return;
      $("receiverIdText").textContent = claimInfo.receiverId || "--";
      $("claimCodeText").textContent = claimInfo.claimCode || "--";
      $("copyClaimUrlButton").disabled = $("openClaimUrlButton").disabled = !claimInfo.claimUrl;
      renderClaimQr();
      $("claimNotice").textContent = claimInfo.claimUrl
        ? "Scan this with your phone camera, or open the link on this phone. You only need to do it once."
        : "The app link appears here once the receiver is on home WiFi.";
    }

    function renderClaimQr() {
      const url = claimInfo?.claimUrl || "";
      $("claimQrBox").classList.toggle("hidden", !url);
      if (!url) return;
      $("claimQrText").textContent = url;
      // Rendered fully client-side with the vendored qrcode-generator library (see the
      // <script> block above this one) instead of a third-party image service - the
      // pairing receiverId/claimCode never leaves the phone, and this still works when
      // the phone has no internet route at all (e.g. viewing this page over the
      // receiver's own local-only setup AP).
      try {
        const qr = qrcode(0, "M");
        qr.addData(url);
        qr.make();
        $("claimQrImage").src = qr.createDataURL(6, 8);
      } catch (error) {
        console.error("Could not render pairing QR code", error);
      }
    }

    // The receiver needs the time for its quiet hours; with no cloud, this phone is its clock.
    async function sendTime() {
      await fetch("/clock", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ utcMs: Date.now() })
      }).catch(() => {});
    }

    async function loadSound() {
      await sendTime();
      soundInfo = await getJson("/sound");
      renderSound();
    }

    function renderSound() {
      if (!soundInfo) return;
      $("soundEnabledInput").checked = Boolean(soundInfo.enabled);
      if (soundInfo.volume != null) {
        $("soundVolumeInput").value = soundInfo.volume;
        $("soundVolumeValue").textContent = soundInfo.volume + "%";
      }
      const fill = (id, options, current) => {
        if (!Array.isArray(options)) return;
        $(id).innerHTML = options.map((o) => `<option value="${escapeHtml(o.key)}">${escapeHtml(o.label)}</option>`).join("");
        if (current) $(id).value = current;
      };
      fill("soundStartupInput", soundInfo.startupOptions, soundInfo.startupSound);
      fill("soundWaterInput", soundInfo.waterOptions, soundInfo.waterSound);
      showSoundStatus();
    }

    function showSoundStatus() {
      $("soundStatusText").textContent = $("soundEnabledInput").checked
        ? "On, volume " + $("soundVolumeInput").value + "%" : "Off";
    }

    // Volume saves on release and plays the chime at the new level; the button replays it.
    async function postSound(body, okText) {
      try {
        const reply = await postJson("/sound", body);
        if (reply.played === false) okText = okText.startsWith("Playing") ? "Not played" : okText.replace(/\.$/, "");
        $("soundNotice").textContent = reply.played === false ? okText + ": the receiver is silent from 8 pm to 10 am." : okText;
        showSoundStatus();
      } catch (error) {
        $("soundNotice").textContent = "Not saved. " + error.message;
      }
    }

    // Saves immediately on toggle - no separate save button for a single on/off setting.
    async function saveSound() {
      const enabled = $("soundEnabledInput").checked;
      try {
        await postJson("/sound", { enabled });
        $("soundNotice").textContent = enabled ? "Sounds are on." : "Sounds are off.";
      } catch (error) {
        $("soundEnabledInput").checked = !enabled;
        $("soundNotice").textContent = "Not saved. " + error.message;
      }
      showSoundStatus();
    }

    function showOrientation(flipped) {
      $("displayFlippedInput").checked = flipped;
      $("orientationStatusText").textContent = flipped ? "Upside down" : "Normal way up";
    }

    async function loadOrientation() {
      showOrientation(Boolean((await getJson("/orientation")).flipped));
    }

    async function saveOrientation() {
      const flipped = $("displayFlippedInput").checked;
      try {
        await postJson("/orientation", { flipped });
        showOrientation(flipped);
        $("orientationNotice").textContent = "Saved.";
      } catch (error) {
        showOrientation(!flipped);
        $("orientationNotice").textContent = "Not saved. " + error.message;
      }
    }

    async function copyText(value, notice) {
      if (!value) return;
      try {
        if (navigator.clipboard && window.isSecureContext) {
          await navigator.clipboard.writeText(value);
        } else {
          const input = document.createElement("textarea");
          input.value = value;
          input.setAttribute("readonly", "");
          input.style.position = "fixed";
          input.style.left = "-9999px";
          input.style.top = "0";
          document.body.appendChild(input);
          input.focus();
          input.select();
          input.setSelectionRange(0, input.value.length);
          const copied = document.execCommand("copy");
          document.body.removeChild(input);
          if (!copied) throw new Error("copy command failed");
        }
        $("claimNotice").textContent = notice;
      } catch (error) {
        $("claimNotice").textContent = "Copy failed. Press and hold this value: " + value;
      }
    }

    // Shared by every save's error path so a non-OK response always reads as a sentence instead of
    // the raw JSON landing in the UI verbatim. The most common one is the receiver's edit window
    // (isAdminActionAllowed() in the sketch).
    async function parseErrorText(response) {
      const bodyText = await response.text();
      let message = bodyText;
      try {
        message = JSON.parse(bodyText).error || bodyText;
      } catch (parseErr) { /* not JSON - keep the raw response text */ }
      return /admin session expired/.test(message)
        ? "The receiver accepts changes for 15 minutes after it starts, and for 15 minutes after each save. Unplug it, plug it back in, then try again."
        : message || "HTTP " + response.status;
    }

    async function saveWifi() {
      const ssid = $("wifiSsidInput").value.trim();
      const password = $("wifiPasswordInput").value;
      const localOnly = $("wifiLocalOnlyInput").checked;
      if (!localOnly && !ssid) {
        $("wifiNotice").textContent = "Enter the network name first.";
        return;
      }
      $("wifiNotice").textContent = "Saving...";
      try {
        await postJson("/wifi", { ssid, password, localOnly });
        $("wifiPasswordInput").value = "";
        $("wifiNotice").textContent = localOnly
          ? `Saved. The receiver is restarting. Join ${setupSsidName()} to reach it.`
          : "Saved. The receiver is restarting. Put this phone back on your home WiFi and watch the receiver's screen for your plants.";
      } catch (error) {
        $("wifiNotice").textContent = "Not saved. " + error.message;
      }
    }

    async function forgetWifi() {
      if (!confirm("Forget the home WiFi? The receiver restarts and stops uploading until you set up WiFi again.")) return;
      $("wifiNotice").textContent = "Forgetting...";
      try {
        await postJson("/wifi", undefined, "DELETE");
        $("wifiPasswordInput").value = "";
        $("wifiNotice").textContent = `Forgotten. The receiver is restarting. Join ${setupSsidName()} to set up WiFi again.`;
      } catch (error) {
        $("wifiNotice").textContent = "Not changed. " + error.message;
      }
    }

    // Calendar-day phrasing for autoCal.lastWateredAtMs - informational only (see
    // receiver-snapshot's deriveAutoCal). The "overdue"/predicted-interval alerting this
    // used to feed was removed 2026-08-17 (see docs/STATUS_HANDOFF.md): the product's
    // whole point is moisture-based alerting, not a calendar prediction, so this is now
    // just a nice-to-have stat, never a color/danger signal.
    //
    // Deliberately compares calendar dates, not "was this within the last 24h" - watering
    // at 11pm and checking at 9am the next morning is only ~10 hours ago but is clearly
    // "yesterday", not "today". A rolling-hours calculation (what this replaced) gets that
    // wrong right up to the 24h mark regardless of where midnight actually fell. This can
    // only be done client-side: the server has no idea what timezone the viewer is in.
    function wateredAgoText(lastWateredAtMs) {
      if (lastWateredAtMs == null || lastWateredAtMs < 0) return null;
      const startOfDay = (ms) => {
        const d = new Date(ms);
        d.setHours(0, 0, 0, 0);
        return d.getTime();
      };
      const dayDiff = Math.round((startOfDay(Date.now()) - startOfDay(lastWateredAtMs)) / 86400000);
      if (dayDiff <= 0) return "watered today";
      if (dayDiff === 1) return "watered yesterday";
      return "watered " + dayDiff + "d ago";
    }

    // 2026-12-17: the card's watering timer in whole days (1-60), or null: the moisture rule decides.
    function waterDaysFor(card) {
      const days = Number(card?.moisture?.waterDays);
      return Number.isFinite(days) && days > 0 ? Math.max(1, Math.min(60, Math.round(days))) : null;
    }

    // Hours to the next watering for a card on the timer, from the last detected watering; null when
    // that is not known or the time is up.
    function waterTimerHoursLeft(days, autoCal) {
      let sinceH = null;
      if (autoCal.lastWateredAtMs != null && autoCal.lastWateredAtMs > 0) sinceH = (Date.now() - autoCal.lastWateredAtMs) / 3600000;
      else if (autoCal.daysSinceLastWatering != null && autoCal.daysSinceLastWatering >= 0) sinceH = autoCal.daysSinceLastWatering * 24;
      if (sinceH == null) return null;
      const left = days * 24 - sinceH;
      return left > 0 ? left : null;
    }

    const plural = (n, word) => n + " " + word + (n === 1 ? "" : "s");

    // "just now", "10 min", "3 h", "2 days"
    function formatAge(ms) {
      const minutes = Math.max(0, Number(ms)) / 60000;
      if (minutes < 1) return "just now";
      if (minutes < 60) return Math.floor(minutes) + " min";
      if (minutes < 48 * 60) return Math.floor(minutes / 60) + " h";
      return Math.floor(minutes / 1440) + " days";
    }
    const agoText = (ms) => formatAge(ms) + (Number(ms) < 60000 ? "" : " ago");

    // What one card says. The states and their order are the physical display's (readCardMoisture() in CardUi.h),
    // so the two never disagree about a plant.
    function plantState(card) {
      const reading = readings[card.sensor] || {};
      const autoCal = reading.autoCal || null;
      const autoEnabled = Boolean(card.moisture?.auto);
      // Not learned yet? No percent, colour or advice: a manual range is not this pot's. With automatic learning off,
      // the card's own dry and wet readings are the range.
      const autoReady = Boolean(autoEnabled && autoCal && autoCal.ready);
      const learning = autoEnabled && !autoReady;
      const dry = autoReady ? autoCal.dryBound : Number(card.moisture?.dry ?? card.dry ?? 120);
      const wet = autoReady ? autoCal.wetBound : Number(card.moisture?.wet ?? card.wet ?? 175);
      // The receiver decides what is too old to act on (moistureStale(), which ignores failed measurements).
      const stale = reading.moistureStale === true;
      // An MSV4 probe's answer is the receiver's own: "ok", "water now" or "overdue", with its water left. Without one
      // (older probes, a manual range, a receiver from before 2026-12-25) it is where the reading lies in that range.
      const verdict = autoReady && !stale ? autoCal.verdict || null : null;
      const percent = stale || learning ? null : verdict ? autoCal.waterLeft ?? null : pct(reading.moisture, dry, wet);
      const region = autoReady && autoCal.region === true;
      const waterNow = region && (verdict ? verdict !== "ok" : percent != null && percent < MOISTURE_WATER_LINE_PCT);
      const tone = verdict ? { ok: "", overdue: "danger" }[verdict] ?? "warn" : moistureFillClass(percent);
      const timerDays = waterDaysFor(card);
      const state = { value: "", word: true, caption: "", notes: [], known: Boolean(verdict) || percent != null, waterNow, stale, bar: null, region, tone };

      if (reading.moisture == null) {
        state.value = "Waiting";
        state.notes.push("No reading since the receiver started. Probes report about every 10 minutes.");
      } else if (stale) {
        state.value = "No reading";
        state.notes.push(reading.sensorFault ? "The probe reports a sensor fault"
          : reading.moistureAgeMs - reading.ageMs > 60000 ? "Last good reading " + agoText(reading.moistureAgeMs)
          : "The probe is out of range or its battery is empty");
      } else if (autoEnabled && !autoReady && autoCal?.outOfSoil === true) {
        state.value = "Not in soil";
        state.notes.push("Put the probe in the pot to start");
      } else if (autoEnabled && !autoReady && autoCal?.uncertain === true) {
        state.value = "Uncertain";
        state.notes.push("Clears by itself about 10 minutes after a restart, or at the next watering.");
      } else if (learning) {
        state.value = "Learning";
        state.notes.push("Getting to know this pot. Water it soon after the probe goes in.");
      } else {
        const wateredNote = autoReady ? wateredAgoText(autoCal.lastWateredAtMs) : null;
        const hoursLeft = timerDays && region && !waterNow ? waterTimerHoursLeft(timerDays, autoCal) : null;
        // MSV4: the bar is water left itself, 0 to 100, with the reminder where the card's own setting puts it. When the
        // reminder is on, a learned range carries only that, so there is a number only with the receiver's own answer.
        const line = Number(reading.moistureScale) === 4 && region ? Number(autoCal.waterLeftLine) || null : null;
        const left = verdict || !waterNow ? percent : null;
        if (hoursLeft != null) {
          state.value = hoursLeft < 24 ? plural(Math.max(1, Math.ceil(hoursLeft)), "hour") : plural(Math.round(hoursLeft / 24), "day");
          state.caption = "until watering";
          state.bar = { width: 100 * hoursLeft / (timerDays * 24) };
        } else if (waterNow) {
          state.value = "Water now";
          if (line && left != null) state.caption = left + "% left";
          if (autoCal.soonerThanUsual === true) state.notes.push("Sooner than usual");
        } else if (autoReady && percent != null) {
          state.value = percent + "%";
          state.word = false;
          state.caption = Number(reading.moistureScale) === 4 ? "water left" : "moisture";
        } else if (verdict) {
          state.value = "Waiting";   // a timer right after a restart: its days are not known yet
        } else {
          state.value = String(reading.moisture);
          state.word = false;
          state.caption = "moisture reading";
        }
        if (line) state.bar = { width: left ?? 0, line };
        if (wateredNote) state.notes.push(wateredNote);
        if (timerDays) state.notes.push("Timer: every " + plural(timerDays, "day"));
        else if (line && !waterNow) state.notes.push("Reminder at " + line + "%");
        if (autoReady && autoCal.dryBoundTrendingLower) state.notes.push("Its driest readings keep getting lower. Worth a look.");
      }
      // Nothing to draw: no reading, still learning, or a timer that has run out.
      if (!state.bar && (percent == null || Number(reading.moistureScale) === 4)) state.bar = { width: autoReady || percent == null ? 0 : percent };
      // An older probe's bar keeps the physical display's layout: a strip below the watering line for "drier than
      // the line", because its percent counts down past zero.
      if (!state.bar) state.bar = { width: barPercent(percent), line: MOISTURE_BAR_NEGATIVE_WIDTH_PCT, range: region };
      state.steady = autoCal?.soonerThanUsual === true;
      return state;
    }

    function moistureBar(state) {
      const { width, line, range } = state.bar;
      const rangeLow = barPercent(MOISTURE_DANGER_PCT);
      return `<div class="bar"><div class="fill ${state.tone}${state.steady ? " steady" : ""}" style="width:${width.toFixed(1)}%"></div>` +
        (line == null ? "" : `<div class="water-line" style="left:${line}%"></div>`) + "</div>" +
        (range ? `<div class="water-now-range"><span style="left:${rangeLow}%;width:${barPercent(MOISTURE_WATER_LINE_PCT) - rangeLow}%"></span></div>` : "");
    }

    const cardName = (card) => card.plant || card.label || "Probe " + card.sensor;

    function renderStatus() {
      if (!config) return;
      const states = config.cards.map((card) => ({ card, state: plantState(card), reading: readings[card.sensor] || {} }));
      setHtml($("statusGrid"), states.map(({ card, state, reading }) => {
        const battery = reading.batteryPercent == null ? null : Number(reading.batteryPercent);
        const batteryClass = batteryFillClass(battery);
        const alert = state.waterNow ? state.tone : "";
        const notes = state.notes.join(" · ");
        return `
          <article class="card ${alert}">
            <div class="card-head">
              <button type="button" class="name" data-sensor="${escapeAttr(card.sensor ?? "")}"><span>${escapeHtml(cardName(card))}</span></button>
              <div class="meta">${reading.ageMs == null ? "Probe " + escapeHtml(card.sensor ?? "-") : escapeHtml(agoText(reading.ageMs))}</div>
              <div class="level"><strong class="${state.word ? "word" : ""}">${escapeHtml(state.value)}</strong>${state.caption ? `<span>${escapeHtml(state.caption)}</span>` : ""}</div>
              ${artPreview(card.art || "sprout_pot", "art")}
            </div>
            ${moistureBar(state)}
            ${notes ? `<div class="notice">${escapeHtml(notes.charAt(0).toUpperCase() + notes.slice(1))}</div>` : ""}
            <div class="card-foot">
              <span class="battery"><i class="${batteryClass}" style="width:${battery ?? 0}%"></i></span>
              <span class="${batteryClass === "danger" ? "low" : ""}">${battery == null ? "Battery unknown" : batteryClass === "danger" ? "Battery low, " + battery + "%" : "Battery " + battery + "%"}</span>
            </div>
          </article>
        `;
      }).join(""));

      const named = (list) => list.map(({ card }) => cardName(card)).join(", ");
      const thirsty = states.filter(({ state }) => state.waterNow);
      const silent = states.filter(({ state }) => state.stale);
      const heard = states.some(({ reading }) => reading.moisture != null);
      const known = states.some(({ state }) => state.known);
      const summary = $("statusSummary");
      summary.classList.toggle("warn", thirsty.length > 0);
      setHtml(summary, !states.length ? "No plants yet<small>Add one in Setup.</small>"
        : (thirsty.length ? "Water now: " + escapeHtml(named(thirsty))
          : known ? "Nothing needs water right now" : heard ? "No watering advice yet" : "Waiting for the probes") +
          (silent.length ? `<small>No recent reading from ${escapeHtml(named(silent))}</small>` : ""));
    }

    function renderDiagnostics() {
      if (!config) return;
      const cards = config.cards.filter((card) => card.sensor);
      const seen = new Set(cards.map((card) => Number(card.sensor)));
      Object.values(readings).forEach((reading) => {
        if (!seen.has(Number(reading.sensor))) cards.push({ sensor: reading.sensor, plant: "Not on a card" });
      });
      setHtml($("diagnosticsList"), cards.map((card) => diagnosticCard(card, readings[card.sensor])).join("") ||
        `<p class="notice">No probes heard yet.</p>`);
    }

    function diagnosticCard(card, reading) {
      const head = (quality) => `
          <div class="diag-head">
            <div class="diag-title">${escapeHtml(cardName(card))}<small>Probe ${escapeHtml(card.sensor)}</small></div>
            <span class="pill ${quality.className}">${quality.label}</span>
          </div>`;
      if (!reading) return `<article class="panel">${head({ label: "Not heard yet", className: "" })}</article>`;
      const missed = Number(reading.missedTotal ?? 0);
      const mv = Number(reading.raw?.batteryMv);
      const quality = reading.sensorFault ? { label: "Sensor fault", className: "bad" }
        : reading.moistureStale ? { label: "Silent", className: "bad" } : signalQuality(Number(reading.rssi));
      // Heard, but its last good measurement is older than its last packet: it is repeating or failing.
      const repeat = reading.measurementAgeMs != null && (reading.measurementAgeAtLeast || reading.measurementAgeMs - reading.ageMs > 60000)
        ? `<p class="notice" style="margin-top:8px">Last new measurement ${reading.measurementAgeAtLeast ? "over " : ""}${escapeHtml(agoText(reading.measurementAgeMs))}</p>` : "";
      return `
        <article class="panel">${head(quality)}
          <div class="diag-grid">
            ${diagCell("Signal", reading.rssi == null ? "--" : reading.rssi + " dBm")}
            ${diagCell("Last heard", formatAge(reading.ageMs))}
            ${diagCell("Battery", mv > 0 ? (mv / 1000).toFixed(2) + " V" : reading.batteryPercent == null ? "--" : reading.batteryPercent + "%")}
            ${diagCell("Missed", missed + " of " + (Number(reading.received ?? 0) + missed))}
          </div>${repeat}
        </article>
      `;
    }

    function diagCell(label, value) {
      return `<div><div class="diag-value">${escapeHtml(value)}</div><div class="diag-label">${label}</div></div>`;
    }

    function signalQuality(rssi) {
      if (!Number.isFinite(rssi)) return { label: "No data", className: "" };
      if (rssi >= -75) return { label: "Strong", className: "good" };
      if (rssi >= -90) return { label: "Usable", className: "warn" };
      return { label: "Weak", className: "bad" };
    }

    // The receiver's own state, read when Diagnostics opens. /bench-data is the one small answer that carries the
    // receiver's clock (nowMs), which turns the cloud's "milliseconds after boot" times into ages.
    async function loadReceiver() {
      const read = async (path) => { try { return await getJson(path); } catch (error) { return {}; } };
      const device = await read("/device");
      const cloud = await read("/cloud");
      const wifi = await read("/wifi");
      const clock = await read("/bench-data");
      const upload = cloud.upload || {};
      const sinceBoot = (ms) => (Number(clock.nowMs) - Number(ms) + 4294967296) % 4294967296;   // millis() wraps at 2^32
      const uploaded = Number(upload.lastSuccessMs) > 0 && Number.isFinite(clock.nowMs) ? sinceBoot(upload.lastSuccessMs) : null;
      const health = device.health || {};
      const meta = config?._meta || {};
      const kb = (bytes) => Math.round(Number(bytes) / 1024) + " KB";
      const facts = [
        ["Software", (device.build || "--").replace(/^Treebeard runtime build /, "")],
        ["WiFi", wifi.connectedSsid ? `${wifi.connectedSsid}, ${wifi.rssi} dBm` : "Not connected"],
        ["Address", wifi.ip ? "http://" + wifi.ip : "--"],
        ["Cloud", !cloud.enabled ? "Not set up yet" : uploaded == null ? "No upload yet" : "Last upload " + agoText(uploaded)],
        ["Waiting to upload", plural(Number(upload.historyQueue?.queued ?? 0), "reading")],
        ["Free memory", health.freeHeapNowBytes ? `${kb(health.freeHeapNowBytes)}, lowest ${kb(health.minFreeHeapEverBytes)}` : "--"],
        ["Last restart", health.resetReason || "--"],
        ["Settings", `Version ${meta.version ?? "--"}, from ${meta.updatedBy === "receiver-local" ? "this page" : meta.updatedBy || "unknown"}`],
      ];
      setHtml($("receiverFacts"), facts.map(([name, value]) => `<dt>${name}</dt><dd>${escapeHtml(value)}</dd>`).join(""));
      $("cloudNotice").textContent = [
        cloud.enabled === false ? "Cloud upload sets itself up once the receiver is on home WiFi." : "",
        upload.lastError ? "Last upload problem: " + upload.lastError + "." : "",
        cloud.configPull?.lastError ? "Last settings check: " + cloud.configPull.lastError + "." : "",
      ].filter(Boolean).join(" ");
    }

    function niceHistoryStep(rough) {
      const mag = Math.pow(10, Math.floor(Math.log10(rough)));
      const norm = rough / mag;
      const step = norm < 1.5 ? 1 : norm < 3 ? 2 : norm < 7 ? 5 : 10;
      return step * mag;
    }

    function formatHistoryValue(v, unit) {
      if (v == null) return "--";
      if (unit === "%") return Math.round(v) + "%";
      return (Math.abs(v) >= 1000 ? Math.round(v) : Math.round(v * 10) / 10).toLocaleString() + (unit ? " " + unit : "");
    }

    // A y-axis label: whole numbers when the grid step is 1 or more, otherwise as many decimals as the step needs, so
    // a chart spanning less than a few units does not label every line with the same rounded number.
    function formatHistoryAxis(v, step, unit) {
      if (Math.abs(v) < step / 1000) v = 0;   // never "-0"
      if (step >= 1000 && v) return (v / 1000).toLocaleString() + "k";
      const decimals = step >= 1 ? 0 : Math.min(4, Math.ceil(-Math.log10(step) - 1e-9));
      return v.toLocaleString([], { minimumFractionDigits: decimals, maximumFractionDigits: decimals }) + (unit === "%" ? "%" : "");
    }

    function formatHistoryTime(t) {
      return new Date(t).toLocaleString([], { month: "short", day: "numeric", hour: "numeric", minute: "2-digit" });
    }

    // Tick times on whole local hours, midnights or months, so a tick is the same round moment on every chart. A range of
    // several days is labelled by date: "6:11 PM" alone does not say which day it was.
    function historyTicks(from, until, maxTicks) {
      const span = until - from, DAY = 86400000;
      const ticks = [];
      const collect = (start, advance, label) => {
        for (const d = start; d.getTime() <= until; advance(d)) {
          if (d.getTime() >= from) ticks.push({ t: d.getTime(), label: label(d) });
        }
      };
      const midnight = new Date(from);
      midnight.setHours(0, 0, 0, 0);
      const date = (d) => d.toLocaleDateString([], { month: "short", day: "numeric" });
      const minutes = [5, 10, 15, 30, 60, 120, 180, 360, 720].find((m) => span / (m * 60000) <= maxTicks);
      if (minutes) {
        collect(midnight, (d) => d.setMinutes(d.getMinutes() + minutes), (d) => d.getHours() + d.getMinutes() === 0 ? date(d)
          : d.toLocaleTimeString([], minutes < 60 ? { hour: "numeric", minute: "2-digit" } : { hour: "numeric" }));
        return ticks;
      }
      const days = [1, 2, 3, 4, 7, 10, 14].find((n) => span / (n * DAY) <= maxTicks);
      if (days) {
        if (midnight.getTime() < from) midnight.setDate(midnight.getDate() + 1);
        collect(midnight, (d) => d.setDate(d.getDate() + days), date);
        return ticks;
      }
      const months = [1, 2, 3, 6, 12].find((n) => span / (n * 30 * DAY) <= maxTicks) || 12;
      midnight.setDate(1);
      collect(midnight, (d) => d.setMonth(d.getMonth() + months), (d) => d.toLocaleDateString([], d.getMonth() === 0 ? { month: "short", year: "numeric" } : { month: "short" }));
      return ticks;
    }

    // Battery History defaults to the familiar derived percentage, but MSV3 and MSV4 rows retain the
    // probe's direct ADC millivolts too. Remember the choice so repeated charger checks open in the same unit.
    const BATTERY_HISTORY_UNIT_STORAGE_KEY = "msv2.historyBatteryUnit.v1";
    let batteryHistoryUnit = "percent";
    try {
      if (localStorage.getItem(BATTERY_HISTORY_UNIT_STORAGE_KEY) === "mv") batteryHistoryUnit = "mv";
    } catch (err) { /* private-browsing etc - fine to keep the percent default */ }

    function setBatteryHistoryUnit(unit) {
      if (unit !== "percent" && unit !== "mv") return;
      batteryHistoryUnit = unit;
      try { localStorage.setItem(BATTERY_HISTORY_UNIT_STORAGE_KEY, unit); } catch (err) { /* persistence is optional */ }
      renderHistoryFromCache();
    }

    function hasRawBatteryMillivolts() {
      return lastHistoryRows.some((row) => {
        const mv = Number(row.raw_battery_mv);
        return row.raw_battery_mv != null && Number.isInteger(mv) && mv >= 0 && mv <= 0xffff;
      });
    }

    function writeBatteryHistoryUnitButtons(rawMvAvailable = hasRawBatteryMillivolts()) {
      // Older MSV2 history has percentage only. Preserve an mV preference while temporarily
      // viewing one of those probes, but render percentage and disable the unavailable choice.
      const effectiveUnit = batteryHistoryUnit === "mv" && rawMvAvailable ? "mv" : "percent";
      const percentButton = $("historyBatteryPercentButton");
      const mvButton = $("historyBatteryMvButton");
      percentButton.classList.toggle("active", effectiveUnit === "percent");
      percentButton.setAttribute("aria-pressed", String(effectiveUnit === "percent"));
      mvButton.classList.toggle("active", effectiveUnit === "mv");
      mvButton.setAttribute("aria-pressed", String(effectiveUnit === "mv"));
      mvButton.disabled = !rawMvAvailable;
      mvButton.title = rawMvAvailable ? "Show direct probe ADC millivolts" : "Raw millivolts are unavailable for this history";
      return effectiveUnit;
    }

    // Battery voltage -> percent curve, ported verbatim from BATTERY_CURVE/batteryMvToPercent()
    // in Treebeard_ESP32_Display_Runtime.ino. Percentage uses measured voltage directly; charging
    // remains visible as a diagnostic but does not apply a cross-probe voltage offset.
    const BATTERY_CURVE = [
      { mv: 4200, pct: 100 }, { mv: 4150, pct: 95 }, { mv: 4110, pct: 90 }, { mv: 4080, pct: 85 }, { mv: 4020, pct: 80 },
      { mv: 3980, pct: 75 }, { mv: 3950, pct: 70 }, { mv: 3910, pct: 65 }, { mv: 3870, pct: 60 }, { mv: 3850, pct: 55 },
      { mv: 3840, pct: 50 }, { mv: 3820, pct: 45 }, { mv: 3800, pct: 40 }, { mv: 3790, pct: 35 }, { mv: 3770, pct: 30 },
      { mv: 3750, pct: 25 }, { mv: 3730, pct: 20 }, { mv: 3710, pct: 15 }, { mv: 3690, pct: 10 }, { mv: 3610, pct: 5 },
      { mv: 3270, pct: 0 },
    ];
    function interpolateBatteryPercent(mv) {
      if (mv >= BATTERY_CURVE[0].mv) return BATTERY_CURVE[0].pct;
      const last = BATTERY_CURVE[BATTERY_CURVE.length - 1];
      if (mv <= last.mv) return last.pct;
      for (let i = 0; i < BATTERY_CURVE.length - 1; i++) {
        const a = BATTERY_CURVE[i], b = BATTERY_CURVE[i + 1];
        if (mv <= a.mv && mv >= b.mv) {
          const frac = (mv - b.mv) / (a.mv - b.mv);
          return b.pct + frac * (a.pct - b.pct);
        }
      }
      return 0;
    }

    function batteryMvToPercent(mv) {
      // A whole percent, as the firmware's uint8_t version returns.
      return Math.round(interpolateBatteryPercent(mv));
    }

    // ---- MSV4 (moisture_scale 4) ----
    // Ports of the receiver's MSV4_* constants and msv4BatteryMvToPercent() /
    // msv4CmDeciPf() / msv4CpDeciPf() / msv4FitRmsE4(). verify_msv4_packet_abi.mjs fails the
    // build if these drift from the firmware.
    const MSV4_MOISTURE_SCALE = 4;
    const MSV4_RSOIL_DECIOHM_MAX = 4000000;
    const MSV4_EC_TEMPCO_PER_C = 0.02;
    const MSV4_EC_REFERENCE_C = 25;
    const MSV4_BATTERY_EMPTY_MV = 3369;
    const MSV4_BATTERY_FULL_MV = 4080;
    const MSV3_BATTERY_FULL_MV = 3870;
    const MSV3_UNREWORKED_SENSOR_ID = 7;

    function isMsv4Row(row) {
      return row != null && Number(row.moisture_scale) === MSV4_MOISTURE_SCALE;
    }

    // MSV3 (scale 2/3) with the lowered harvester ceiling: the plain curve scaled so
    // MSV3_BATTERY_FULL_MV is 100 %. Port of msv3BatteryMvToPercent() in the firmware.
    function msv3BatteryMvToPercent(mv) {
      const percent = interpolateBatteryPercent(mv) * 100 / interpolateBatteryPercent(MSV3_BATTERY_FULL_MV);
      return Math.round(Math.min(100, percent));
    }

    // Share of the cell's usable charge: the standard curve rescaled between the harvester's
    // load cut-off and its charge limit.
    function msv4BatteryMvToPercent(mv) {
      const empty = interpolateBatteryPercent(MSV4_BATTERY_EMPTY_MV);
      const full = interpolateBatteryPercent(MSV4_BATTERY_FULL_MV);
      const percent = (interpolateBatteryPercent(mv) - empty) * 100 / (full - empty);
      return Math.round(Math.min(100, Math.max(0, percent)));
    }

    // bare_tank_fdc_counts on an MSV4 row: bits 0-15 Cm in 0.1 pF, bits 16-23 Cp in 0.1 pF,
    // bits 24-31 fit RMS residual in 1e-4 of drive, bits 32-47 Cd in 0.01 pF (0 when the probe's firmware did not
    // send it, before application 262152). Division, not bit operators: the word exceeds JavaScript's 32-bit range.
    function msv4Diagnostics(row) {
      if (!isMsv4Row(row) || row.bare_tank_fdc_counts == null) return null;
      const word = Number(row.bare_tank_fdc_counts);
      if (!Number.isInteger(word) || word < 0 || word > 0xFFFFFFFFFFFF) return null;
      const cdCentiPf = Math.floor(word / 4294967296) % 65536;
      return { cmPf: (word % 65536) / 10, cdPf: cdCentiPf ? cdCentiPf / 100 : null };
    }

    // True when the probe reported its ceiling: nothing was conducting between the plates
    // (blade in air, or no soil contact). That is a state, not a 400 kohm measurement.
    function msv4IsOpen(row) {
      return isMsv4Row(row) && Number(row.raw_fdc_counts) >= MSV4_RSOIL_DECIOHM_MAX;
    }

    // Soil resistance in ohms as the probe sent it, or null when the row is not a valid MSV4
    // reading. The saturated value is returned as-is: it means nothing was conducting.
    function msv4RsoilOhm(row) {
      if (!isMsv4Row(row) || row.raw_fdc_counts == null) return null;
      const deci = Number(row.raw_fdc_counts);
      return Number.isInteger(deci) && deci > 0 && deci <= MSV4_RSOIL_DECIOHM_MAX ? deci / 10 : null;
    }

    // nRF52840 die temperature in C. On an MSV4 row raw_moisture_khz holds it in quarter-degrees;
    // rows from probe application 262148 have none.
    function msv4DieTempC(row) {
      if (!isMsv4Row(row) || row.raw_moisture_khz == null) return null;
      const quarterC = Number(row.raw_moisture_khz);
      return Number.isInteger(quarterC) && quarterC >= -160 && quarterC <= 340 ? quarterC / 4 : null;
    }

    // The same correction calibrateMsv4Moisture() applies. Null when the reading is saturated
    // (there is no resistance to correct) or the row carries no tip temperature.
    function msv4Rsoil25Ohm(row) {
      const rsoil = msv4RsoilOhm(row);
      if (rsoil == null || rsoil * 10 >= MSV4_RSOIL_DECIOHM_MAX || row.board_temp_quarter_c == null) return null;
      const factor = Math.max(0.25, 1 + MSV4_EC_TEMPCO_PER_C * (row.board_temp_quarter_c / 4 - MSV4_EC_REFERENCE_C));
      return rsoil * factor;
    }

    // Battery percent, one point per reading, from that reading's own voltage. 2026-12-24 (maintainer: "remove the
    // smoothed curves in the history tab"): nothing in History is averaged across readings. Rows with no stored voltage
    // (before migration 032, or a probe on the old packet format) show the percent the receiver stored.
    function batteryPercentSeries(rows) {
      return rows.flatMap((row) => {
        if (row.rawBatteryMv == null || row.rawCharging == null) {
          return row.batteryPercent == null ? [] : [{ t: row.t, v: row.batteryPercent }];
        }
        return [{ t: row.t, v: row.msv4 ? msv4BatteryMvToPercent(row.rawBatteryMv)
          : row.msv3Ceiling ? msv3BatteryMvToPercent(row.rawBatteryMv)
          : batteryMvToPercent(row.rawBatteryMv) }];
      });
    }

    // Exact stored ADC values for charger/harvester diagnostics. Deliberately no
    // voltage-to-percent conversion: each point must remain the millivolts the probe reported.
    function rawBatteryMillivoltSeries(rows) {
      return rows.flatMap((row) => {
        const mv = Number(row.rawBatteryMv);
        return row.rawBatteryMv != null && Number.isInteger(mv) && mv >= 0 && mv <= 0xffff
          ? [{ t: row.t, v: mv }]
          : [];
      });
    }

    // Rows from the most recent loadHistory() fetch, cached so the battery %/mV switch redraws with no refetch.
    let lastHistoryRows = [];
    // The probe those rows belong to. The selector can already show another one while its rows
    // are still loading, and the reminder line belongs to the probe the rows came from.
    let lastHistorySensor = null;
    // 2026-12-24 (maintainer: "the x axis does not line up on all the plots"): the one time axis every History chart
    // draws on, so the same moment sits at the same place on all of them. loadHistoryInner() sets it with the rows.
    // Never give a chart its own range: before this, two charts used the selected range and the rest their own data.
    let historyTimeRange = null;
    let dryingCache = null;

    // 2026-12-24 (maintainer: "the plots are showing the old waterings system and not the new simple 10% one"): the
    // percent of water left at which this probe's card shows WATER NOW, or null when the card is on a watering timer.
    // It comes from the card's own setting, as the firmware reads it (cacheTemperatureCompensationModes(): the first
    // card that sets one wins; blank = WaterLeft.h DEFAULT_LINE), never from the probe's live reading: after a receiver
    // restart there is none for up to 10 minutes, and the charts then drew the retired drying-speed rule's 25% lines.
    const DEFAULT_REMINDER_LINE = 10;
    function reminderLineFor(sensor) {
      const cards = (config?.cards || []).filter(c => Number(c.sensor) === Number(sensor));
      const firstSet = (key) => cards.map(c => Number(c.moisture?.[key])).find(v => v > 0);
      if (firstSet("waterDays")) return null;
      const line = firstSet("waterLine");
      return line ? Math.round(Math.max(5, Math.min(60, line))) : DEFAULT_REMINDER_LINE;
    }

    function renderWaterLeftHistory(series, isMsv4, from, until, markers) {
      $("historyWaterLeftSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until);
      const line = reminderLineFor(lastHistorySensor);
      $("historyReminderHelp").textContent = line == null
        ? "This plant is on a watering timer. Its reminder counts days since watering, not water left."
        : "The dashed line is the reminder. The receiver says WATER NOW at " + line + "% or less, and keeps saying it until watering. This chart can differ slightly from the card because it uses uploaded readings.";
      renderHistoryChart("WaterLeft", points, HISTORY_COLORS.water, "%", {
        maxGapMs: 3600000, markers, tank: true, tall: true, dayTicks: true,
        refLines: line == null ? [] : [{ v: line, label: "Reminder " + line + "%" }],
        emptyText: series == null ? "Water left is unavailable right now." : "No estimate yet. A new probe needs at least 12 hours in soil.",
      });
    }

    // The fall between two 24 h medians of soil C over the fastest such fall this cycle (slope.ts slopeHourly ratio).
    // Informational since 2026-12-24: the reminder is the water-left line above, so this chart has no threshold and no
    // WATER NOW marks.
    function renderDryingHistory(series, isMsv4, from, until, markers) {
      $("historyDryingSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until && p.ratio != null)
        .map(p => ({ ...p, v: 100 * p.ratio }));
      // 2026-12-17 (maintainer): the break after each watering is the settling period. The rule has no drying speed
      // until it has two days to compare: its first point is 48 h after the watering (drying-history.ts). Shade
      // each cycle mark up to its first plotted point, or 48 h, whichever comes first.
      const settleMs = 48 * 3600000;
      const marks = (markers || []).slice().sort((a, b) => a.t - b.t);
      const bands = marks.map((m, k) => {
        const next = k + 1 < marks.length ? marks[k + 1].t : Infinity;
        const first = points.find(p => p.t > m.t && p.t < next);
        return { from: m.t, to: Math.min(first ? first.t : m.t + settleMs, next, until), label: "learning" };
      }).filter(b => b.to > b.from);
      const lastMark = marks.length ? marks[marks.length - 1] : null;
      const settlingNow = lastMark && !points.some(p => p.t > lastMark.t) && until - lastMark.t < settleMs;
      renderHistoryChart("Drying", points, HISTORY_COLORS.drying, "%", {
        maxGapMs: 3600000, markers, tank: true, tall: true, bands,
        emptyText: series == null ? "Drying speed is unavailable right now."
          : settlingNow ? "Learning how fast the soil dries."
          : "No speed recorded here. The first takes about 2 days after a watering.",
      });
      $("historyDryingSignal").textContent = settlingNow
        ? "Next drying speed: " + new Date(lastMark.t + settleMs).toLocaleString([], { weekday: "long", hour: "numeric", minute: "2-digit" }) + "."
        : "";
      $("historyDryingSignal").classList.toggle("hidden", !settlingNow);
    }

    // 2026-12-15: the History groups. A group with no visible chart for this probe is hidden; each group's open/closed
    // state is remembered in this browser.
    const HISTORY_GROUPS = ["historyGroupCorrection", "historyGroupDevice", "historyGroupRaw"];
    function updateHistoryGroups() {
      for (const id of HISTORY_GROUPS) {
        $(id).classList.toggle("hidden", !$(id).querySelector(":scope > section:not(.hidden)"));
      }
    }
    for (const id of HISTORY_GROUPS) {
      const group = $(id);
      const saved = localStorage.getItem("historyGroupOpen:" + id);
      if (saved !== null) group.open = saved === "1";
      group.addEventListener("toggle", () => localStorage.setItem("historyGroupOpen:" + id, group.open ? "1" : "0"));
    }
    updateHistoryGroups();

    // Colour follows the quantity. The first four pass the colour-blind and contrast checks as a set on --panel; raw and
    // health signals share one neutral, since each sits alone in its own titled chart, or beside the corrected line.
    const HISTORY_COLORS = { water: "#3987e5", drying: "#d55181", temperature: "#c98500", battery: "#199e70", raw: "#7f9bb3", corrected: "#b06fe0" };

    // One chart per quantity, each built from whole rows so nothing is paired across rows. A chart with no readings for
    // this probe is hidden, unless it has something to say about why (emptyText).
    function showHistoryChart(name, points, color, unit, options = {}) {
      $("history" + name + "Section").classList.toggle("hidden", !points.length && !options.emptyText);
      renderHistoryChart(name, points, color, unit, options);
    }

    function renderHistoryFromCache() {
      const isMsv4 = lastHistoryRows.some(isMsv4Row);
      const historySeries = (valueOf, secondOf) => lastHistoryRows
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: valueOf(r), v2: secondOf?.(r) }))
        .filter((point) => point.v != null && Number.isFinite(point.v));

      const moisturePoints = lastHistoryRows
        .filter((r) => r.moisture != null)
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.moisture }));
      // An MSV4 probe's soil moisture is the water-left chart; its stored moisture number is not drawn.
      showHistoryChart("Moisture", isMsv4 ? [] : moisturePoints, HISTORY_COLORS.water, "", { tall: true });

      // board_temp_quarter_c is the blade-tip thermistor on MSV4 and the chip at the board end on MSV3; MSV2 has none.
      $("historyTempTitle").textContent = isMsv4 ? "Soil temperature" : "Board temperature";
      showHistoryChart("Temp", historySeries((r) => (r.board_temp_quarter_c == null ? null : r.board_temp_quarter_c / 4)),
        HISTORY_COLORS.temperature, "°C");

      const batteryRows = lastHistoryRows.map((r) => ({
        t: new Date(r.received_at).getTime(),
        rawBatteryMv: r.raw_battery_mv,
        rawCharging: r.raw_charging,
        batteryPercent: r.battery_percent,
        msv4: isMsv4Row(r),
        msv3Ceiling: (Number(r.moisture_scale) === 2 || Number(r.moisture_scale) === 3) &&
          Number($("historySensorSelect").value) !== MSV3_UNREWORKED_SENSOR_ID,
      }));
      const batteryPercentPoints = batteryPercentSeries(batteryRows);
      const batteryMillivoltPoints = rawBatteryMillivoltSeries(batteryRows);
      const inMillivolts = writeBatteryHistoryUnitButtons(batteryMillivoltPoints.length > 0) === "mv";
      // Percent on a fixed 0-100 axis: stretched to fit, a 5-point measurement wobble looks like a failing battery.
      showHistoryChart("Battery", inMillivolts ? batteryMillivoltPoints : batteryPercentPoints, HISTORY_COLORS.battery,
        inMillivolts ? "mV" : "%", { tank: !inMillivolts });
      showHistoryChart("Rssi", historySeries((r) => (r.rssi == null ? null : Number(r.rssi))), HISTORY_COLORS.raw, "dBm");
      showHistoryChart("Msv4DieTemp", historySeries(msv4DieTempC), HISTORY_COLORS.raw, "°C");

      // Resistance and Cm exist only while something conducts. An open reading keeps the chart on screen and says so,
      // instead of drawing the ceiling as if it had been measured.
      const msv4Rows = lastHistoryRows.filter(isMsv4Row);
      const openNow = msv4Rows.length > 0 && msv4IsOpen(msv4Rows[msv4Rows.length - 1]);
      showHistoryChart("Msv4Rsoil", historySeries((r) => (msv4IsOpen(r) ? null : msv4RsoilOhm(r)), msv4Rsoil25Ohm), HISTORY_COLORS.raw, "Ω",
        isMsv4 ? { tall: true, label: "Measured", second: { label: "Corrected to 25 °C", color: HISTORY_COLORS.corrected },
          emptyText: "Open circuit the whole time: the blade was not touching soil.", latestText: openNow ? "Open" : "" } : {});
      showHistoryChart("Msv4Cd", historySeries((r) => msv4Diagnostics(r)?.cdPf), HISTORY_COLORS.raw, "pF");
      showHistoryChart("Msv4Cm", historySeries((r) => (msv4IsOpen(r) ? null : msv4Diagnostics(r)?.cmPf)), HISTORY_COLORS.raw, "pF");
      updateHistoryGroups();
    }

    // ---- The one chart renderer ----
    // Each chart is drawn at its real width in pixels and redrawn when that changes, so text is never scaled down on a
    // phone. All of them share historyTimeRange and the same left margin, so the same moment sits at the same place on
    // each, and pointing at one marks that moment on all of them.
    const historyCharts = new Map();
    const SVG_NS = "http://www.w3.org/2000/svg";

    function svgNode(parent, tag, attributes, text) {
      const node = document.createElementNS(SVG_NS, tag);
      for (const [name, value] of Object.entries(attributes)) node.setAttribute(name, value);
      if (text != null) node.textContent = text;
      parent.appendChild(node);
      return node;
    }

    function renderHistoryChart(name, points, color, unit, options = {}) {
      historyCharts.set(name, { name, points, color, unit, options });
      drawHistoryChart(name);
    }

    function writeHistoryReadout(name, value, time) {
      const strong = document.createElement("b"), small = document.createElement("span");
      strong.textContent = value;
      small.textContent = time;
      $("history" + name + "Latest").replaceChildren(...(value ? [strong] : []), ...(time ? [small] : []));
    }

    // The key of a chart with a second line (options.second, drawn from each point's v2). It carries the two values too.
    function writeHistoryLegend(name, lines, values) {
      $("history" + name + "Legend").replaceChildren(...lines.map((line, i) => {
        const item = document.createElement("span"), key = document.createElement("i"), value = document.createElement("b");
        key.style.background = line.color;
        value.textContent = values[i] || "";
        item.append(key, line.label + " ", value);
        return item;
      }));
    }

    function drawHistoryChart(name) {
      const chart = historyCharts.get(name);
      const { points, color, unit, options } = chart;
      const svg = $("history" + name + "Chart");
      const wrap = svg.parentElement;
      const tooltip = $("history" + name + "Tooltip");
      const width = Math.round(wrap.clientWidth);
      chart.width = width;
      chart.show = chart.clear = null;
      if (!width) return;   // hidden, or in a closed group: the resize observer draws it when it appears
      svg.replaceChildren();
      tooltip.style.opacity = 0;
      wrap.querySelector(".chart-empty")?.remove();
      svg.classList.toggle("hidden", !points.length);
      if (!points.length) {
        const empty = document.createElement("p");
        empty.className = "chart-empty";
        empty.textContent = options.emptyText || "No data yet.";
        wrap.appendChild(empty);
        writeHistoryReadout(name, "", "");
        if (options.second) writeHistoryLegend(name, [], []);
        return;
      }

      // dayTicks adds a row under the plot for the days-since-watering ticks (see below).
      const dayRow = options.dayTicks ? 18 : 0;
      const padL = 42, padR = 8, padT = 10, padB = 22 + dayRow;
      const height = (options.tall ? 200 : 150) + dayRow;
      const plotW = width - padL - padR, plotH = height - padT - padB, bottom = padT + plotH;
      const tMin = historyTimeRange?.from ?? points[0].t;
      const tMax = historyTimeRange?.until ?? points[points.length - 1].t;
      const tSpan = Math.max(1, tMax - tMin);

      const second = options.second && { ...options.second, points: points.filter((p) => p.v2 != null).map((p) => ({ t: p.t, v: p.v2 })) };
      const lines = [{ label: options.label, color, points }, ...(second ? [second] : [])];
      const refLines = options.refLines || [];
      let vMin = Infinity, vMax = -Infinity;
      for (const { v } of [...lines.flatMap((line) => line.points), ...refLines]) { vMin = Math.min(vMin, v); vMax = Math.max(vMax, v); }
      if (options.tank) {   // a level: always from empty to at least full
        vMin = Math.min(0, vMin);
        vMax = vMax > 100 ? vMax * 1.04 : 100;
      } else {
        const pad = (vMax - vMin) * 0.1 || 1;
        vMin = vMin >= 0 ? Math.max(0, vMin - pad) : vMin - pad;
        vMax += pad;
      }
      const x = (t) => padL + ((t - tMin) / tSpan) * plotW;
      const y = (v) => padT + (1 - (v - vMin) / (vMax - vMin)) * plotH;
      const text = (attributes, value, fill) => {
        const node = svgNode(svg, "text", { class: "chart-axis", ...attributes }, value);
        if (fill) node.style.fill = fill;
      };

      svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
      svg.setAttribute("height", height);
      const last = points[points.length - 1];
      const title = svg.closest("section").querySelector(".chart-title span").textContent;
      let low = Infinity, high = -Infinity;
      for (const { v } of points) { low = Math.min(low, v); high = Math.max(high, v); }
      svg.setAttribute("aria-label", `${title}: ${formatHistoryValue(last.v, unit)} on ${formatHistoryTime(last.t)}. ` +
        `Between ${formatHistoryValue(low, unit)} and ${formatHistoryValue(high, unit)} since ${formatHistoryTime(tMin)}.` +
        (second ? ` ${second.label}: ${formatHistoryValue(last.v2, unit)}.` : ""));

      const yStep = niceHistoryStep((vMax - vMin) / 4);
      for (let v = Math.ceil(vMin / yStep) * yStep; v <= vMax; v += yStep) {
        svgNode(svg, "line", { x1: padL, x2: width - padR, y1: y(v), y2: y(v), class: "chart-grid" });
        text({ x: padL - 6, y: y(v) + 4, "text-anchor": "end" }, formatHistoryAxis(v, yStep, unit));
      }
      for (const tick of historyTicks(tMin, tMax, Math.max(2, Math.floor(plotW / 60)))) {
        svgNode(svg, "line", { x1: x(tick.t), x2: x(tick.t), y1: padT, y2: bottom, class: "chart-grid" });
        if (x(tick.t) > 20 && x(tick.t) < width - 20) text({ x: x(tick.t), y: height - 6, "text-anchor": "middle" }, tick.label);
      }

      // 2026-12-17 (maintainer: "needs some type of info in the history saying (settling period) ... to explain the
      // break in the plot"): shaded spans with a label under the cycle-mark labels, drawn under the data.
      for (const b of options.bands || []) {
        const x0 = x(Math.max(b.from, tMin)), x1 = x(Math.min(b.to, tMax));
        if (x1 <= x0) continue;
        svgNode(svg, "rect", { x: x0, y: padT, width: Math.max(1, x1 - x0), height: plotH, fill: "#9aa4b2", "fill-opacity": 0.12 });
        if (x1 - x0 >= 54) text({ x: (x0 + x1) / 2, y: padT + 28, "text-anchor": "middle" }, b.label);
      }

      // 2026-12-15: vertical cycle marks from the cloud (plant-dashboard cycleMarks): solid green where a watering was
      // detected, dashed grey where the probe went into soil. Labels are skipped where they would collide.
      let lastMarkLabelX = -Infinity;
      for (const m of options.markers || []) {
        if (m.t < tMin || m.t > tMax) continue;
        const mx = x(m.t);
        const watering = m.kind === "watering";
        const markColor = watering ? "#3ddc97" : "#9aa4b2";
        svgNode(svg, "line", { x1: mx, x2: mx, y1: padT, y2: bottom, stroke: markColor, "stroke-width": watering ? 1.5 : 1, ...(watering ? {} : { "stroke-dasharray": "4,4" }) });
        if (mx - lastMarkLabelX > 60) {
          const nearEnd = mx > width - padR - 60;
          text({ x: nearEnd ? mx - 4 : mx + 4, y: padT + 11, "text-anchor": nearEnd ? "end" : "start" }, watering ? "watered" : "in soil", markColor);
          lastMarkLabelX = mx;
        }
      }

      // 2026-12-15 (maintainer: "add like ticks on the bottom that show days since detected waterings"): one tick
      // per whole day after each cycle mark, counting again from 1 at the next mark. The cloud also sends the last
      // mark before the range, so a range that starts mid-cycle still counts from that watering.
      if (dayRow) {
        const dayMs = 86400000;
        const anchors = (options.markers || []).filter(m => m.t <= tMax).sort((a, b) => a.t - b.t);
        let lastDayLabelX = -Infinity;
        let drawn = 0;
        anchors.forEach((a, k) => {
          const next = k + 1 < anchors.length ? anchors[k + 1].t : Infinity;
          for (let d = 1; a.t + d * dayMs < next && a.t + d * dayMs <= tMax; d++) {
            const t = a.t + d * dayMs;
            if (t < tMin) continue;
            svgNode(svg, "line", { x1: x(t), x2: x(t), y1: bottom, y2: bottom + 5, stroke: "#3ddc97", "stroke-opacity": 0.7 });
            drawn++;
            if (x(t) - lastDayLabelX >= 26 && x(t) <= width - 10) {
              text({ x: x(t), y: bottom + 16, "text-anchor": "middle" }, d + "d", "#3ddc97");
              lastDayLabelX = x(t);
            }
          }
        });
        // A range shorter than a day between ticks: say where it sits instead.
        const lastAnchor = anchors[anchors.length - 1];
        if (!drawn && lastAnchor) {
          text({ x: width - padR, y: bottom + 16, "text-anchor": "end" },
            ((tMax - lastAnchor.t) / dayMs).toFixed(1) + " days since " + (lastAnchor.kind === "watering" ? "watering" : "going into soil"), "#3ddc97");
        }
      }

      // Every reading is drawn and none is averaged. The line breaks where readings are missing (three hours, or six
      // times the usual spacing), so an outage never looks like a steady change.
      const spacing = points.slice(1).map((p, i) => p.t - points[i].t).sort((a, b) => a - b);
      const maxGapMs = options.maxGapMs ?? Math.max(3 * 3600000, 6 * (spacing[spacing.length >> 1] || 0));
      for (const line of lines) {
        svgNode(svg, "path", {
          d: line.points.map((p, i) => {
            const move = i === 0 || p.t - line.points[i - 1].t > maxGapMs;
            return `${move ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}${move ? " l0,0" : ""}`;
          }).join(" "),
          fill: "none", stroke: line.color, "stroke-width": options.tall ? 2 : 1.5, "stroke-linejoin": "round", "stroke-linecap": "round",
        });
      }

      // 2026-12-17: horizontal threshold lines (the reminder line). Labelled at the left: the line it warns about
      // arrives from the upper left and ends at the lower right.
      for (const r of refLines) {
        svgNode(svg, "line", { x1: padL, x2: width - padR, y1: y(r.v), y2: y(r.v), stroke: "#ffad39", "stroke-width": 1.5, "stroke-dasharray": "6,4" });
        text({ x: padL + 4, y: y(r.v) - 5 }, r.label, "#ffad39");
      }

      const dot = (attributes) => svgNode(svg, "circle", { fill: color, stroke: "#17212b", "stroke-width": 2, ...attributes });
      dot({ cx: x(last.t), cy: y(last.v), r: 5 });
      if (last.v2 != null) dot({ cx: x(last.t), cy: y(last.v2), r: 5, fill: second.color });
      const crosshair = svgNode(svg, "line", { y1: padT, y2: bottom, class: "chart-crosshair", opacity: 0 });
      const hoverDot = dot({ r: 5, opacity: 0 });
      const secondDot = second && dot({ r: 5, opacity: 0, fill: second.color });

      const nearest = (t) => {
        let lo = 0, hi = points.length - 1;
        while (lo < hi) {
          const mid = (lo + hi) >> 1;
          if (points[mid].t < t) lo = mid + 1; else hi = mid;
        }
        return lo > 0 && t - points[lo - 1].t < points[lo].t - t ? points[lo - 1] : points[lo];
      };
      chart.snap = (clientX) => {
        const at = tMin + ((clientX - svg.getBoundingClientRect().left - padL) / plotW) * tSpan;
        const t = Math.max(tMin, Math.min(tMax, at)), p = nearest(t);
        return Math.abs(p.t - t) > maxGapMs ? t : p.t;
      };
      chart.show = (t, pointed) => {
        const p = nearest(t);
        const missing = Math.abs(p.t - t) > maxGapMs;
        const values = missing ? [] : [formatHistoryValue(p.v, unit), formatHistoryValue(p.v2, unit)];
        const value = missing ? "No reading" : second ? lines.map((line, i) => line.label + " " + values[i]).join(" · ") : values[0];
        const detail = !missing && options.detail ? options.detail(p) : "";
        crosshair.setAttribute("x1", x(t));
        crosshair.setAttribute("x2", x(t));
        crosshair.setAttribute("opacity", 1);
        hoverDot.setAttribute("cx", x(p.t));
        hoverDot.setAttribute("cy", y(p.v));
        hoverDot.setAttribute("opacity", missing ? 0 : 1);
        if (second) {
          writeHistoryLegend(name, lines, values);
          secondDot.setAttribute("cx", x(p.t));
          secondDot.setAttribute("cy", y(p.v2 ?? p.v));
          secondDot.setAttribute("opacity", missing || p.v2 == null ? 0 : 1);
        }
        writeHistoryReadout(name, second && !missing ? "" : value, formatHistoryTime(missing ? t : p.t) + (detail ? " · " + detail : ""));
        tooltip.style.opacity = pointed ? 1 : 0;
        if (!pointed) return;
        tooltip.querySelector(".tt-value").textContent = value + (detail ? " · " + detail : "");
        tooltip.querySelector(".tt-time").textContent = formatHistoryTime(missing ? t : p.t);
        const half = tooltip.offsetWidth / 2;
        tooltip.style.left = Math.max(half, Math.min(width - half, x(t))) + "px";
        tooltip.style.top = (missing ? padT + plotH / 2 : Math.max(padT + 44, y(p.v))) + "px";
      };
      chart.clear = () => {
        crosshair.setAttribute("opacity", 0);
        hoverDot.setAttribute("opacity", 0);
        tooltip.style.opacity = 0;
        if (second) {
          secondDot.setAttribute("opacity", 0);
          writeHistoryLegend(name, lines, options.latestText ? [] : [formatHistoryValue(last.v, unit), formatHistoryValue(last.v2, unit)]);
        }
        writeHistoryReadout(name, options.latestText || (second ? "" : formatHistoryValue(last.v, unit)), formatHistoryTime(last.t));
      };
      chart.clear();
    }

    for (const wrap of document.querySelectorAll("#historyView .chart-wrap")) {
      const svg = wrap.querySelector("svg.chart");
      const name = svg.id.replace(/^history|Chart$/g, "");
      const point = (event) => {
        const chart = historyCharts.get(name);
        if (!chart?.snap || !chart.show) return;
        const t = chart.snap(event.clientX);
        // A finger covers the tooltip, so touch reads the values in the chart headers instead.
        for (const other of historyCharts.values()) other.show?.(t, other === chart && event.pointerType === "mouse");
      };
      const leave = () => { for (const chart of historyCharts.values()) chart.clear?.(); };
      svg.addEventListener("pointerdown", point);
      svg.addEventListener("pointermove", point);
      svg.addEventListener("pointerleave", leave);
      svg.addEventListener("pointercancel", leave);
      // Drawn on the next frame: drawing can change the height of the box being observed.
      new ResizeObserver(() => requestAnimationFrame(() => {
        const chart = historyCharts.get(name);
        if (chart && Math.round(wrap.clientWidth) !== chart.width) drawHistoryChart(name);
      })).observe(wrap);
    }

    // The plant and range last looked at, remembered in this browser.
    const HISTORY_SENSOR_STORAGE_KEY = "historySensor.v1";
    const HISTORY_RANGE_STORAGE_KEY = "historyRange.v1";
    try {
      const saved = localStorage.getItem(HISTORY_RANGE_STORAGE_KEY);
      if (saved && [...$("historyRangeSelect").options].some((o) => o.value === saved)) $("historyRangeSelect").value = saved;
    } catch (err) { /* private-browsing etc - fine to keep the default */ }

    function rememberHistoryView() {
      try {
        localStorage.setItem(HISTORY_SENSOR_STORAGE_KEY, $("historySensorSelect").value);
        // Not "Choose dates": the dates themselves are not kept, so it would reopen on nothing.
        if ($("historyRangeSelect").value !== "custom") localStorage.setItem(HISTORY_RANGE_STORAGE_KEY, $("historyRangeSelect").value);
      } catch (err) { /* persistence is optional */ }
    }

    function populateHistorySensorSelect() {
      const select = $("historySensorSelect");
      const seen = new Set();
      const options = [];
      (config?.cards || []).forEach((card) => {
        if (card.sensor && !seen.has(Number(card.sensor))) {
          seen.add(Number(card.sensor));
          options.push([card.sensor, card.plant || ("Probe " + card.sensor)]);
        }
      });
      Object.values(readings).forEach((r) => {
        if (r.sensor && !seen.has(Number(r.sensor))) {
          seen.add(Number(r.sensor));
          options.push([r.sensor, "Probe " + r.sensor]);
        }
      });
      let wanted = select.value;
      try { wanted = wanted || localStorage.getItem(HISTORY_SENSOR_STORAGE_KEY); } catch (err) { /* persistence is optional */ }
      const html = options.map(([id, label]) => `<option value="${Number(id)}">${escapeHtml(label)}</option>`).join("");
      if (select.lastHtml !== html) {   // rebuilding an open list would close it
        select.lastHtml = html;
        select.innerHTML = html;
      }
      if (wanted && options.some(([id]) => String(id) === String(wanted))) select.value = wanted;
    }

    // The edge function probes the selected window's row count before downloading its
    // payload and returns at most 2400 evenly spaced readings. Sparse windows keep every
    // row; dense windows (such as Alocasia GP's >100k-row week) return one row out of every
    // N. 2400 is more than two points per pixel on the widest chart here, so transmitting
    // more would add load time without visible chart detail. Keep in sync with
    // plant-dashboard/index.ts's HISTORY_POINT_BUDGET.
    const HISTORY_BATCH_ROWS = 2400;
    // Circuit breaker on browser round trips, not a "how much data should exist"
    // assumption - the real stop condition is the server's `hasMore` flag below, which
    // reflects whether its own internal pagination actually ran out of rows (a previous
    // version inferred this from page size instead and broke as soon as the platform's
    // per-call row cap didn't match this constant - see git history on this comment).
    const HISTORY_MAX_BATCHES = 10;

    function shareTokenStorageKey() {
      return "msv2.shareToken." + ((claimInfo && claimInfo.receiverId) || "");
    }

    // Self-mints a household share token from this receiver's own claim info (already
    // fetched locally via /claim, no cloud round-trip needed for that part) and caches
    // it, mirroring the same share-token model web/plant-dashboard uses. Pass
    // forceRefresh after a 401 to discard a revoked/stale cached token and mint a fresh one.
    async function getOrMintShareToken(forceRefresh = false) {
      if (!forceRefresh && shareToken) return shareToken;

      const storageKey = shareTokenStorageKey();
      if (!forceRefresh) {
        const cached = localStorage.getItem(storageKey);
        if (cached) {
          shareToken = cached;
          return shareToken;
        }
      }

      const response = await fetch(SHARE_API_BASE + "/api/share-claim", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ receiverId: claimInfo.receiverId, claimCode: claimInfo.claimCode }),
      });
      const body = await response.json();
      if (!response.ok || !body.ok || !body.share?.share_token) {
        throw new Error(body.error || ("HTTP " + response.status));
      }

      shareToken = body.share.share_token;
      localStorage.setItem(storageKey, shareToken);
      return shareToken;
    }

    async function fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying) {
      let query = `receiverId=${encodeURIComponent(claimInfo.receiverId)}&sensorId=${encodeURIComponent(sensor)}` +
        `&sinceHours=${encodeURIComponent(hours)}&beforeId=${beforeId}&limit=${HISTORY_BATCH_ROWS}`;
      // Extra, optional upper bound alongside sinceHours - lets a custom range pin an exact
      // historical window (e.g. 2026-10-29 through 2026-10-31) instead of always reading
      // through whatever's newest right now. Omitted entirely for the preset-range case.
      if (untilMs) query += `&untilMs=${encodeURIComponent(untilMs)}`;
      if (includeDrying && !beforeId) query += "&dryingRate=1";
      return fetch(`${SHARE_API_BASE}/api/share-history?${query}`, {
        cache: "no-store",
        headers: { "Authorization": "Bearer " + token },
      });
    }

    // Fetches straight from this browser to Supabase - no longer proxied through the
    // receiver's own blocking HTTPClient, which shared the ESP32's single loop with
    // display rendering and froze the physical display for the length of the whole
    // paginated fetch (a real, documented incident - see docs/STATUS_HANDOFF.md).
    //
    // historyRequestId guards against a stale response clobbering a fresh one: the 30s
    // auto-refresh (see init() below) and a tab-switch-triggered call can overlap, and
    // pagination time varies, so an older call can resolve AFTER a newer one and would
    // otherwise blindly overwrite the chart it just rendered with out-of-date rows. Each
    // call captures its own id and checks it's still current before touching the DOM;
    // a superseded call just quietly stops.
    let historyRequestId = 0;
    // Set for the duration of any in-flight loadHistory() call (any caller - tab open,
    // sensor/range change, or the 30s auto-refresh below), cleared only by whichever call
    // is still current when it finishes. A wide range (14-30 days) can take many sequential
    // Supabase pages to walk and may run past 30s; without this flag the auto-refresh timer
    // would fire mid-load, bump historyRequestId, and restart pagination from scratch every
    // tick - never letting a wide-range load finish (it looked like the view kept resetting
    // and reloading forever).
    let historyLoadInFlight = false;

    async function loadHistory() {
      const requestId = ++historyRequestId;
      const isCurrent = () => requestId === historyRequestId;
      historyLoadInFlight = true;
      try {
        await loadHistoryInner(isCurrent);
      } finally {
        if (isCurrent()) historyLoadInFlight = false;
      }
    }

    let lastHistoryView = "";

    // Nothing to show for this plant and range: never leave the previous plant's charts under its name.
    function clearHistory(message) {
      $("historyNotice").textContent = message;
      $("historyView").classList.remove("loading");
      lastHistoryView = "";
      document.querySelectorAll("#historyView .chart-wrap").forEach((wrap) => wrap.closest("section").classList.add("hidden"));
      updateHistoryGroups();
    }

    async function loadHistoryInner(isCurrent) {
      populateHistorySensorSelect();
      const sensor = $("historySensorSelect").value;
      if (!sensor) return clearHistory("No plants yet. Add one in Setup.");

      // Custom dates are extra, alongside the hour presets, not a replacement - the API still
      // only understands "sinceHours back from now" plus an optional untilMs upper bound, so
      // a custom start date gets converted into however many hours back from *now* it is.
      let hours, untilMs = null, startMs = null;
      if ($("historyRangeSelect").value === "custom") {
        const startVal = $("historyCustomStart").value;
        const endVal = $("historyCustomEnd").value;
        if (!startVal || !endVal) {
          $("historyNotice").textContent = "Pick a start and an end date.";
          return;
        }
        startMs = new Date(startVal + "T00:00:00").getTime();
        // End date is inclusive through the end of that day, not just midnight at its start.
        untilMs = new Date(endVal + "T23:59:59.999").getTime();
        if (!Number.isFinite(startMs) || !Number.isFinite(untilMs) || untilMs < startMs) {
          $("historyNotice").textContent = "The end date must be on or after the start date.";
          return;
        }
        hours = Math.max(1, Math.ceil((Date.now() - startMs) / 3600_000));
      } else {
        hours = $("historyRangeSelect").value;
      }
      rememberHistoryView();
      const now = Date.now();
      const from = startMs ?? now - hours * 3600000;
      const until = Math.min(untilMs || now, now);
      const key = [claimInfo?.receiverId, sensor, hours, untilMs, Math.floor(now / 3600000)].join("|");
      const includeDrying = dryingCache?.key !== key;
      let dryingSeries = includeDrying ? null : dryingCache.series;
      let waterLeftSeries = includeDrying ? null : dryingCache.waterLeft;
      let markSeries = includeDrying ? null : dryingCache.marks;
      // A new plant or range dims the charts until its readings arrive; the timed refresh of the same view does not.
      const view = [claimInfo?.receiverId, sensor, $("historyRangeSelect").value, startMs, untilMs].join("|");
      if (view !== lastHistoryView) {
        $("historyView").classList.add("loading");
        $("historyNotice").textContent = "Loading...";
      }

      // Batches walk backward from the most recent row (beforeId=0 means "start at the
      // newest"), not forward from the start of the window - a dense window can hold
      // far more rows than one batch, and paginating forward from the oldest end meant
      // the chart silently stalled short of "now" instead of ever reaching it, worse the
      // wider the selected range. Each batch comes back newest-first; the whole assembled
      // list is reversed once at the end for chronological rendering.
      const pages = [];
      let beforeId = 0;
      let truncated = false;
      let totalReadings = null;
      let sampleEvery = 1;
      try {
        let token = await getOrMintShareToken();

        for (let page = 0; page < HISTORY_MAX_BATCHES; page++) {
          let response = await fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying);
          if (response.status === 401) {
            token = await getOrMintShareToken(true);
            response = await fetchHistoryPage(token, sensor, hours, beforeId, untilMs, includeDrying);
          }

          const body = await response.json();
          if (!isCurrent()) return;
          if (!response.ok || !body.ok) return clearHistory("History is unavailable: " + (body.error || "HTTP " + response.status));

          const page_rows = body.readings || [];
          if (!beforeId && includeDrying) {
            dryingSeries = body.dryingRate ?? null;
            waterLeftSeries = body.waterLeft ?? null;
            markSeries = body.cycleMarks ?? null;
          }
          pages.push(...page_rows);
          const bodyTotalReadings = Number(body.totalReadings);
          const bodySampleEvery = Number(body.sampleEvery);
          if (Number.isFinite(bodyTotalReadings) && bodyTotalReadings >= 0) {
            totalReadings = Math.floor(bodyTotalReadings);
          }
          if (Number.isFinite(bodySampleEvery) && bodySampleEvery >= 1) {
            sampleEvery = Math.floor(bodySampleEvery);
          }
          if (!body.hasMore) break;

          // A hasMore response without a cursor row cannot make forward progress. Treat it
          // as a partial result instead of throwing while dereferencing the empty array or
          // spinning until the circuit breaker.
          if (!page_rows.length) {
            truncated = true;
            break;
          }

          beforeId = page_rows[page_rows.length - 1].id;
          // Ran out of batches, not out of data: the server said hasMore, so the
          // requested window almost certainly has more rows before beforeId that this
          // load never fetched. Say so below rather than reporting a plain count that
          // looks complete.
          if (page === HISTORY_MAX_BATCHES - 1) truncated = true;
        }

        if (!isCurrent()) return;
        // A custom start date is sent as whole hours back from now, so the server can return up to an hour of rows
        // from before it; those would draw to the left of the shared time axis.
        const rows = pages.reverse().filter((r) => new Date(r.received_at).getTime() >= from);
        if (!rows.length) return clearHistory("No readings from this plant in this time range.");
        let historySummary = sampleEvery > 1 && totalReadings != null
          ? `${rows.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (sampled every ${sampleEvery})`
          : `${rows.length.toLocaleString()} readings`;
        if (truncated) historySummary += ". Older readings in this range were not loaded.";
        $("historyNotice").textContent = historySummary;
        // `moisture` is the receiver-derived measurement as received (raw_battery_mv alongside it from migration 032
        // on). The charts plot these, not the receiver's stored display_moisture/battery_percent.
        lastHistoryRows = rows;
        lastHistorySensor = Number(sensor);
        lastHistoryView = view;
        // The shared axis runs from the first reading in the selected range (so a probe newer than the range, or "All
        // time", leaves no blank left side) to the end of the range. The last reading can be a moment past `until`:
        // that was this browser's clock before the fetch, and received_at is the server's.
        historyTimeRange = {
          from: new Date(rows[0].received_at).getTime(),
          until: Math.max(until, new Date(rows[rows.length - 1].received_at).getTime()),
        };
        renderHistoryFromCache();
        if (Array.isArray(dryingSeries)) dryingCache = { key, series: dryingSeries, waterLeft: waterLeftSeries, marks: markSeries };
        const { from: axisFrom, until: axisUntil } = historyTimeRange;
        renderWaterLeftHistory(waterLeftSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        renderDryingHistory(dryingSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        $("historyView").classList.remove("loading");
      } catch (err) {
        if (!isCurrent()) return;
        const message = /fetch|network|load failed/i.test(err.message) ? "Could not reach the cloud. History needs this device to be online." : "History is unavailable: " + err.message;
        // A failed refresh of what is already on screen keeps it there.
        if (view === lastHistoryView) $("historyNotice").textContent = message;
        else clearHistory(message);
      }
    }

    // Forces one sensor's learned range back into "learning" mode from fresh data (see
    // docs/STATUS_HANDOFF.md's redesign item 3) - for cases like moving a probe to a new
    // plant/pot, where the old learned range no longer means anything. Server-side, this
    // just moves the calibration window's lower bound forward (msv2_reset_sensor_calibration);
    // History-tab data is untouched. Same share-token pattern as loadHistory.
    // Supabase returns an ISO timestamp. Migration 048 delivers it to
    // the receiver in whole seconds. A different probe's reset cannot confirm this one.
    function checkSavedReset(status) {
      const reading = readings[status.dataset.resetSensor];
      const saved = Number(reading?.autoCal?.receiverSlope?.savedResetAt);
      if (saved >= Number(status.dataset.resetAt)) {
        status.textContent = "Reset saved on the receiver. Learning from new readings.";
        delete status.dataset.resetAt;
      }
    }

    async function resetSensorCalibration(button) {
      const index = button.dataset.index;
      const sensorId = Number(button.dataset.sensor);
      if (!confirm("Reset the learned moisture range for this plant? It will show as \"learning\" again until enough new data comes in.")) {
        return;
      }
      const status = document.querySelector(`[data-reset-status="${index}"]`);
      button.disabled = true;
      if (status) {
        delete status.dataset.resetAt;
        status.textContent = "Resetting...";
      }
      try {
        let token = await getOrMintShareToken();
        const post = (t) => fetch(SHARE_API_BASE + "/api/share-autocal-reset", {
          method: "POST",
          headers: { "Content-Type": "application/json", "Authorization": "Bearer " + t },
          body: JSON.stringify({ receiverId: claimInfo.receiverId, sensorId }),
        });
        let response = await post(token);
        if (response.status === 401) {
          token = await getOrMintShareToken(true);
          response = await post(token);
        }
        const body = await response.json();
        if (!response.ok || !body.ok) {
          throw new Error(body.error || ("HTTP " + response.status));
        }
        // The reset above went straight to Supabase - this receiver has no way to know
        // it happened otherwise, and would keep showing the stale pre-reset range for up
        // to ~10 minutes (its normal autocal poll cadence). Nudge it to refresh in ~10s
        // instead. Best-effort: the reset itself already succeeded either way, so a
        // failure here just means the usual ~10-minute wait instead of ~10 seconds.
        try {
          await fetch("/autocal-refresh", { method: "POST" });
        } catch (refreshErr) {
          // ignored - see comment above
        }
        if (status) {
          const scale = Number(readings[sensorId]?.moistureScale);
          const stamp = Math.floor(Date.parse(body.resetAt) / 1000);
          if (scale && scale !== 4) {
            status.textContent = "Reset received by the cloud. The receiver will refresh its calibration.";
          } else if (stamp > 0) {
            status.dataset.resetSensor = String(sensorId);
            status.dataset.resetAt = String(stamp);
            status.textContent = "Waiting for the receiver to save the reset. Keep it online and in range of the probe. This can take up to 10 minutes.";
          } else {
            status.textContent = "The cloud accepted the reset. Check the receiver for Learning before relying on this pot.";
          }
        }
        await loadReadings();
        renderStatus();
      } catch (err) {
        if (status) status.textContent = "Reset failed: " + err.message;
      } finally {
        button.disabled = false;
      }
    }

    // The settings as last loaded or saved, as collectConfig() writes them: anything different is an unsaved change.
    let savedConfigText = "";
    function hasUnsavedChanges() {
      return Boolean(config) && JSON.stringify(collectConfig()) !== savedConfigText;
    }

    function updateSaveBar() {
      const changed = hasUnsavedChanges();
      $("saveButton").disabled = $("reloadButton").disabled = !changed;
      $("saveButton").textContent = changed ? "Save to display" : "No changes to save";
    }

    function renderEditors(openIndex = -1) {
      const editorList = $("editorList");
      editorList.innerHTML = "";
      config.cards.forEach((card, index) => {
        const dry = Number(card.moisture?.dry ?? card.dry ?? 120);
        const wet = Number(card.moisture?.wet ?? card.wet ?? 175);
        const presetName = presetFor(dry, wet);
        const autoEnabled = Boolean(card.moisture?.auto);
        // MSV4 estimated water left, 5 to 60 percent. Blank uses 10.
        const waterLine = Number(card.moisture?.waterLine);
        const waterLineValue = Number.isFinite(waterLine) && waterLine > 0 ? String(waterLine) : "";
        // 2026-12-17: the watering timer. Days between waterings for this pot. 2026-12-24 (maintainer: "a toggle for the
        // x amount of days or the 10% rule"): the Soil moisture / Number of days choice is saved as this field alone, set
        // for the timer and absent for the soil rule, which is how the receiver and the cloud already read it.
        const waterDaysValue = waterDaysFor(card) ? String(waterDaysFor(card)) : "";
        const temperatureCompensation = ["off", "learning", "active"].includes(
          card.moisture?.temperatureCompensation)
          ? card.moisture.temperatureCompensation
          : "learning";
        const item = document.createElement("details");
        item.className = "panel plant-edit";
        item.open = index === openIndex;
        item.innerHTML = `
          <summary>${artPreview(card.art || "sprout_pot")}<span class="panel-title"><span data-name></span><small data-about></small></span></summary>
          <div class="stack">
            <label>Plant name<input data-field="plant" data-index="${index}" value="${escapeAttr(card.plant || "")}" maxlength="24" autocomplete="off"></label>
            <div class="row">
              <label>Probe number<input type="number" min="1" max="16" inputmode="numeric" data-field="sensor" data-index="${index}" value="${card.sensor || index + 1}"></label>
              <label>Picture<select data-field="art" data-index="${index}">${options(artOptions, card.art || "sprout_pot")}</select></label>
            </div>
            <div class="stack auto-settings msv4-only">
              <fieldset class="reminder-mode">
                <legend>Remind me by</legend>
                <label><input type="radio" name="reminder-${index}" value="soil" data-field="reminder" data-index="${index}" ${waterDaysValue ? "" : "checked"}>Soil moisture</label>
                <label><input type="radio" name="reminder-${index}" value="days" data-field="reminder" data-index="${index}" ${waterDaysValue ? "checked" : ""}>Number of days</label>
              </fieldset>
              <label class="days-setting">Days after watering<input type="number" min="1" max="60" step="1" inputmode="numeric" data-field="waterDays" data-index="${index}" value="${waterDaysValue}">
                <span>The count starts when the probe goes into the soil. Every watering or soaking rain restarts it by itself.</span></label>
              <label class="line-setting">Remind me at this much water left (%)<input type="number" min="5" max="60" step="1" placeholder="10" inputmode="numeric" data-field="waterLine" data-index="${index}" value="${waterLineValue}">
                <span>10% unless you change it. A higher number reminds you sooner. The reminder stays on until watering.</span></label>
            </div>
            <p class="notice older-only">This older probe learns its own watering point, so there is no reminder to set.</p>
            <details class="sub">
              <summary>More settings</summary>
              <div class="stack">
                <label class="switch">Learn wet and dry levels by itself<input type="checkbox" data-field="auto" data-index="${index}" ${autoEnabled ? "checked" : ""}>
                  <span>Leave this on. Watering reminders need it.</span></label>
                <div class="stack manual-settings">
                  <label>Plant type<select data-field="preset" data-index="${index}">${presetOptions(presetName)}</select><span>Fills in both readings below.</span></label>
                  <div class="row">
                    <label>Dry reading<input type="number" min="0" max="4095" data-field="dry" data-index="${index}" value="${dry}"></label>
                    <label>Wet reading<input type="number" min="0" max="4095" data-field="wet" data-index="${index}" value="${wet}"></label>
                  </div>
                </div>
                <label class="msv3-only">Temperature correction<select data-field="temperatureCompensation" data-index="${index}">${options(temperatureCompensationOptions, temperatureCompensation)}</select></label>
                <div class="stack auto-settings reset-row">
                  <button type="button" class="ghost" data-action="reset-cal" data-index="${index}" data-sensor="${card.sensor || index + 1}">Learn this pot again</button>
                  <span class="notice" data-reset-status="${index}">Use this after moving the probe to another pot. Your history stays saved.</span>
                </div>
                <button type="button" class="danger" data-action="delete" data-index="${index}">Remove plant</button>
              </div>
            </details>
          </div>
        `;
        if (!autoEnabled) item.querySelector(".sub").open = true;
        updateEditor(item);
        editorList.appendChild(item);
      });
    }

    // The days a plant starts with when it is first switched to the timer.
    const DEFAULT_TIMER_DAYS = 10;
    function reminderByDays(item) {
      return item.querySelector('[data-field="reminder"][value="days"]').checked;
    }

    // Some settings apply to one probe generation only. The probe says which it is in every reading (moistureScale: 1
    // MSV2, 2 and 3 MSV3, 4 MSV4). Before it has been heard, it is taken for the current one, MSV4. Hiding a setting
    // never changes its saved value.
    function showProbeSettings(item) {
      const field = (name) => item.querySelector('[data-field="' + name + '"]');
      const scale = Number(readings[field("sensor").value]?.moistureScale) || 4;
      const auto = field("auto").checked;
      item.querySelectorAll(".auto-settings").forEach((el) => el.classList.toggle("hidden", !auto || (el.matches(".msv4-only") && scale !== 4)));
      item.querySelector(".older-only").classList.toggle("hidden", scale === 4 || !auto);
      item.querySelector(".msv3-only").classList.toggle("hidden", scale !== 2 && scale !== 3);
      const timer = reminderByDays(item);
      const days = Number(field("waterDays").value) || DEFAULT_TIMER_DAYS;
      const about = !auto ? "fixed levels" : scale !== 4 ? "learns its own watering point"
        : timer ? "every " + plural(days, "day")
        : "reminder at " + (Number(field("waterLine").value) || DEFAULT_REMINDER_LINE) + "% water left";
      const text = "Probe " + (field("sensor").value || "?") + ", " + about;
      const line = item.querySelector("[data-about]");
      if (line.textContent !== text) line.textContent = text;
    }

    function updateEditor(item) {
      const field = name => item.querySelector('[data-field="' + name + '"]');
      const auto = field("auto").checked;
      const timer = reminderByDays(item);
      item.querySelectorAll(".manual-settings input, .manual-settings select").forEach(el => el.disabled = auto);
      field("waterDays").disabled = !auto || !timer;
      field("waterLine").disabled = !auto || timer;
      item.querySelector(".manual-settings").classList.toggle("hidden", auto);
      item.querySelector(".line-setting").classList.toggle("hidden", timer);
      item.querySelector(".days-setting").classList.toggle("hidden", !timer);
      showProbeSettings(item);
      // The reset goes to the probe number the receiver has saved, so it waits until a changed number is saved.
      const reset = item.querySelector('[data-action="reset-cal"]');
      if (Number(reset.dataset.sensor) !== Number(field("sensor").value)) reset.closest(".reset-row").classList.add("hidden");
      const n = Number(field("sensor").dataset.index) + 1;
      item.querySelector("[data-name]").textContent = field("plant").value.trim() || "Plant " + n;
      item.querySelector("summary img").src = artSrc(field("art").value);
    }

    function options(pairs, selected) {
      return pairs.map(([value, label]) => `<option value="${value}" ${value === selected ? "selected" : ""}>${label}</option>`).join("");
    }

    function presetOptions(selected) {
      return Object.entries(presets).map(([value, preset]) => `<option value="${value}" ${value === selected ? "selected" : ""}>${preset.label}</option>`).join("");
    }

    function presetFor(dry, wet) {
      for (const [name, preset] of Object.entries(presets)) {
        if (preset.dry === dry && preset.wet === wet) return name;
      }
      return "custom";
    }

    function collectConfig() {
      const next = JSON.parse(JSON.stringify(config));
      next.title = $("titleInput").value.trim() || "Plant Monitoring Center";
      next.cards = Array.isArray(next.cards) ? next.cards : [];
      document.querySelectorAll("[data-field]").forEach((input) => {
        const index = Number(input.dataset.index);
        const field = input.dataset.field;
        const card = next.cards[index];
        if (!card) return;
        if (!card.moisture) card.moisture = {};
        if (field === "plant") card.plant = input.value.trim() || ("Probe " + (card.sensor || index + 1));
        if (field === "sensor") card.sensor = Number(input.value || index + 1);
        if (field === "art") card.art = input.value;
        if (field === "auto") card.moisture.auto = input.checked;
        if (field === "temperatureCompensation") card.moisture.temperatureCompensation = input.value;
        if (field === "dry") card.moisture.dry = Number(input.value || 0);
        if (field === "wet") card.moisture.wet = Number(input.value || 0);
        if (field === "waterDays") {
          const days = Number(input.value);
          if (reminderByDays(input.closest(".plant-edit"))) {
            card.moisture.waterDays = days > 0 ? Math.round(Math.max(1, Math.min(60, days))) : DEFAULT_TIMER_DAYS;
          } else {
            delete card.moisture.waterDays;
          }
        }
        if (field === "waterLine") {
          const line = Number(input.value);
          if (input.value.trim() !== "" && Number.isFinite(line) && line > 0) {
            card.moisture.waterLine = Math.round(Math.max(5, Math.min(60, line)));
          } else {
            delete card.moisture.waterLine;
          }
        }
      });
      syncLayoutWithCards(next);
      return next;
    }

    function layoutForCardCount(count) {
      const total = Math.max(1, Math.min(MAX_PLANTS, Number(count) || 1));
      if (total === 1) return { columns: 1, rows: 1 };
      if (total === 2) return { columns: 2, rows: 1 };
      if (total === 3) return { columns: 3, rows: 1 };
      if (total === 4) return { columns: 2, rows: 2 };
      if (total <= 6) return { columns: 3, rows: 2 };
      if (total <= 8) return { columns: 4, rows: 2 };
      if (total === 9) return { columns: 3, rows: 3 };
      if (total <= 12) return { columns: 4, rows: 3 };
      return { columns: 4, rows: 4 };
    }

    function syncLayoutWithCards(next) {
      const layout = layoutForCardCount(next.cards.length);
      next.layout = {
        type: next.layout?.type || "grid",
        orientation: next.layout?.orientation || "landscape",
        columns: layout.columns,
        rows: layout.rows,
        gap: Number(next.layout?.gap ?? 6),
        padding: Number(next.layout?.padding ?? 6)
      };
    }

    function nextSensorId(cards) {
      const used = new Set((cards || []).map((card) => Number(card.sensor || 0)).filter(Boolean));
      for (let sensor = 1; sensor <= MAX_PLANTS; sensor += 1) {
        if (!used.has(sensor)) return sensor;
      }
      return Math.min(MAX_PLANTS, (cards || []).length + 1);
    }

    function addPlantCard() {
      if (!config) return;
      const saved = config;
      config = collectConfig();
      if (config.cards.length >= MAX_PLANTS) {
        config = saved;
        $("setupNotice").textContent = "The display holds up to 16 plants.";
        return;
      }
      const sensor = nextSensorId(config.cards);
      config.cards.push({
        sensor,
        plant: "Plant " + sensor,
        art: "sprout_pot",
        moisture: { dry: 120, wet: 175, auto: true, temperatureCompensation: "learning" }
      });
      syncLayoutWithCards(config);
      renderEditors(config.cards.length - 1);
      $("editorList").lastElementChild.querySelector("[data-field=plant]").focus();
      $("setupNotice").textContent = "Set the probe number to the one on the probe in this pot, then save.";
      updateSaveBar();
    }

    async function saveConfig(event) {
      event.preventDefault();
      // The browser's own check cannot point at a box inside a closed plant: it would refuse to save without a word.
      const wrong = [...$("editorList").querySelectorAll("input:invalid")].find((input) => !input.closest(".hidden"));
      if (wrong) {
        for (let el = wrong.closest("details"); el; el = el.parentElement.closest("details")) el.open = true;
        wrong.reportValidity();
        $("setupNotice").textContent = "Not saved. One number is out of range.";
        return;
      }
      // Collect into a local candidate, not the shared `config` - mutating the shared
      // one before the save is confirmed made a failed/rejected save (e.g. an expired
      // admin session) look like it took effect: the Status tab reads `config` too, so
      // it would show the new range even though the receiver's file never changed.
      const candidate = collectConfig();
      if (candidate.cards.length > MAX_PLANTS) {
        $("setupNotice").textContent = "The display holds up to 16 plants. Remove some before saving.";
        return;
      }
      const sensorIds = candidate.cards.map((card) => Number(card.sensor || 0));
      const duplicateSensorId = sensorIds.find((id, index) => sensorIds.indexOf(id) !== index);
      if (duplicateSensorId) {
        $("setupNotice").textContent = `Two plants use probe ${duplicateSensorId}. Give each plant its own probe number.`;
        return;
      }
      $("saveButton").disabled = true;
      $("saveButton").textContent = "Saving...";
      try {
        await postJson("/ui", candidate);
        config = candidate;
        savedConfigText = JSON.stringify(candidate);
        $("setupNotice").textContent = "Saved. The display is up to date.";
        await loadConfig().catch(() => {});   // the save went through, whether or not this re-read does
      } catch (err) {
        $("setupNotice").textContent = "Not saved. " + err.message;
      }
      updateSaveBar();
    }

    function escapeHtml(value) {
      return String(value).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
    }

    function escapeAttr(value) {
      return escapeHtml(value).replace(/`/g, "&#96;");
    }

    for (const view of VIEWS) $(view + "Tab").addEventListener("click", () => openTab(view));
    // A tap on a plant's card opens its history.
    $("statusGrid").addEventListener("click", (event) => {
      const sensor = event.target.closest("[data-sensor]")?.dataset.sensor;
      if (!sensor) return;
      populateHistorySensorSelect();
      $("historySensorSelect").value = sensor;
      openTab("history");
    });
    $("historySensorSelect").addEventListener("change", loadHistory);
    $("historyRangeSelect").addEventListener("change", () => {
      $("historyCustomRangeRow").classList.toggle("hidden", $("historyRangeSelect").value !== "custom");
      loadHistory();
    });
    $("historyCustomApply").addEventListener("click", loadHistory);

    writeBatteryHistoryUnitButtons(false);
    $("historyBatteryPercentButton").addEventListener("click", () => setBatteryHistoryUnit("percent"));
    $("historyBatteryMvButton").addEventListener("click", () => setBatteryHistoryUnit("mv"));
    $("receiverRefreshButton").addEventListener("click", loadReceiver);
    $("wifiSaveButton").addEventListener("click", saveWifi);
    $("wifiForgetButton").addEventListener("click", forgetWifi);
    $("wifiLocalOnlyInput").addEventListener("change", updateWifiControls);
    $("wifiShowPasswordInput").addEventListener("change", () => {
      $("wifiPasswordInput").type = $("wifiShowPasswordInput").checked ? "text" : "password";
    });
    $("soundEnabledInput").addEventListener("change", saveSound);
    $("displayFlippedInput").addEventListener("change", saveOrientation);
    $("soundVolumeInput").addEventListener("input", () => {
      $("soundVolumeValue").textContent = $("soundVolumeInput").value + "%";
    });
    $("soundVolumeInput").addEventListener("change", () => {
      const volume = Number($("soundVolumeInput").value);
      postSound({ volume, play: "water" }, "Volume " + volume + "% saved.");
    });
    $("soundTestButton").addEventListener("click", () => postSound({ play: "water" }, "Playing the water alert."));
    $("soundPlayStartupButton").addEventListener("click", () => postSound({ play: "startup" }, "Playing the startup sound."));
    $("soundStartupInput").addEventListener("change", () => {
      postSound({ startupSound: $("soundStartupInput").value, play: "startup" }, "Startup sound saved.");
    });
    $("soundWaterInput").addEventListener("change", () => {
      postSound({ waterSound: $("soundWaterInput").value, play: "water" }, "Water alert sound saved.");
    });
    $("copyReceiverIdButton").addEventListener("click", () => copyText(claimInfo?.receiverId, "Receiver ID copied."));
    $("copyClaimCodeButton").addEventListener("click", () => copyText(claimInfo?.claimCode, "Claim code copied."));
    $("copyClaimUrlButton").addEventListener("click", () => copyText(claimInfo?.claimUrl, "App link copied."));
    $("openClaimUrlButton").addEventListener("click", () => {
      if (claimInfo?.claimUrl) window.location.href = claimInfo.claimUrl;
    });
    $("reloadButton").addEventListener("click", async () => {
      try {
        await loadConfig();
        $("setupNotice").textContent = "Changes undone.";
      } catch (error) {
        $("setupNotice").textContent = "Could not reach the receiver. Your changes are still here, not saved.";
      }
    });
    $("addPlantButton").addEventListener("click", addPlantCard);
    $("configForm").addEventListener("submit", saveConfig);
    $("titleInput").addEventListener("input", updateSaveBar);
    $("editorList").addEventListener("input", event => {
      if (event.target.dataset.field) updateEditor(event.target.closest(".plant-edit"));
      updateSaveBar();
    });
    $("editorList").addEventListener("change", (event) => {
      const input = event.target;
      const item = input.closest(".plant-edit");
      if ((input.dataset.field === "waterDays" || input.dataset.field === "waterLine") && Number(input.value) > 0) {
        input.value = Math.round(Math.max(input.min, Math.min(input.max, Number(input.value))));   // what will be saved
      }
      if (input.dataset.field === "reminder" || input.dataset.field === "waterDays") {
        // Never leave the timer without a number. On "change", not "input", so the box can be cleared to retype it.
        const days = item.querySelector('[data-field="waterDays"]');
        if (reminderByDays(item) && !(Number(days.value) > 0)) days.value = DEFAULT_TIMER_DAYS;
      }
      const preset = input.dataset.field === "preset" ? presets[input.value] : null;
      if (preset && preset.dry != null) {
        item.querySelector('[data-field="dry"]').value = preset.dry;
        item.querySelector('[data-field="wet"]').value = preset.wet;
      }
      if (input.dataset.field) updateEditor(item);
      updateSaveBar();
    });
    $("editorList").addEventListener("click", (event) => {
      const resetButton = event.target.closest("button[data-action='reset-cal']");
      if (resetButton) {
        resetSensorCalibration(resetButton);
        return;
      }
      const button = event.target.closest("button[data-action='delete']");
      if (!button) return;
      const index = Number(button.dataset.index);
      if (!confirm("Remove this plant from the display? It goes away when you save.")) return;
      config = collectConfig();
      config.cards.splice(index, 1);
      syncLayoutWithCards(config);
      renderEditors();
      $("setupNotice").textContent = "Plant removed. Save to update the display.";
      updateSaveBar();
    });

    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/sw.js").catch(() => {});
    }

    (async function init() {
      // The receiver answers one request at a time, so these run in turn. The plants come first and are retried until
      // they load; after that, one part failing never stops the rest.
      while (true) {
        try { await loadConfig(); break; } catch (error) {
          setLive(false);
          await new Promise((resolve) => setTimeout(resolve, 3000));
        }
      }
      await loadReadings();
      // A phone with this page in the background asks for nothing until it is looked at again.
      setInterval(() => { if (!document.hidden) loadReadings(); }, 3000);
      document.addEventListener("visibilitychange", () => { if (!document.hidden) loadReadings(); });
      setInterval(sendTime, 60000);
      setInterval(() => {
        if (!document.hidden && !$("historyView").classList.contains("hidden") && !historyLoadInFlight) loadHistory();
      }, 120000);
      const part = async (load, statusId) => {
        try { await load(); } catch (error) { if (statusId) $(statusId).textContent = "Could not read this from the receiver"; }
      };
      await part(loadWifi, "wifiStatusText");
      await part(loadClaim);
      // Straight to the WiFi form on a receiver that has no network yet; otherwise back to the page last open.
      const wanted = window.location.hash.slice(1);
      if (needsWifiSetup() && !VIEWS.includes(wanted)) {
        $("wifiPanel").open = true;
        if (!$("statusView").classList.contains("hidden")) setTab("setup");
      } else if (VIEWS.includes(wanted) && wanted !== "status" && !$("statusView").classList.contains("hidden")) {
        openTab(wanted);
      }
      await part(loadSound, "soundStatusText");
      await part(loadOrientation, "orientationStatusText");
    })();
  </script>
</body>
</html>
)rawliteral";

const char TREEBEARD_WEB_MANIFEST[] PROGMEM = R"rawliteral(
{
  "name": "Display Center",
  "short_name": "Display Center",
  "description": "Local plant status and setup for the Treebeard display hub.",
  "start_url": "/app",
  "scope": "/",
  "display": "standalone",
  "background_color": "#0e141b",
  "theme_color": "#0e141b",
  "icons": [
    {
      "src": "/app-icon.svg",
      "sizes": "any",
      "type": "image/svg+xml",
      "purpose": "any maskable"
    }
  ]
}
)rawliteral";

const char TREEBEARD_SERVICE_WORKER_JS[] PROGMEM = R"rawliteral(
const TREEBEARD_CACHE = "msv2-app-v3";
const TREEBEARD_SHELL = ["/app", "/manifest.webmanifest", "/app-icon.svg"];

self.addEventListener("install", (event) => {
  event.waitUntil(caches.open(TREEBEARD_CACHE).then((cache) => cache.addAll(TREEBEARD_SHELL)));
  self.skipWaiting();
});

self.addEventListener("activate", (event) => {
  event.waitUntil(
    caches.keys().then((keys) => Promise.all(keys.filter((key) => key !== TREEBEARD_CACHE).map((key) => caches.delete(key))))
  );
  self.clients.claim();
});

self.addEventListener("fetch", (event) => {
  const url = new URL(event.request.url);
  if (url.pathname === "/data" || url.pathname === "/ui") {
    event.respondWith(fetch(event.request));
    return;
  }
  event.respondWith(fetch(event.request).catch(() => caches.match(event.request)));
});
)rawliteral";

const char TREEBEARD_APP_ICON_SVG[] PROGMEM = R"rawliteral(
<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 256 256">
  <rect width="256" height="256" rx="56" fill="#0e141b"/>
  <rect x="56" y="154" width="144" height="42" rx="12" fill="#d96b8a"/>
  <rect x="76" y="186" width="104" height="18" rx="8" fill="#7f3f2d"/>
  <path d="M128 158c0-36 0-64 0-96" stroke="#f5f7fa" stroke-width="12" stroke-linecap="round"/>
  <path d="M125 89c-31-8-48-24-51-48 32 1 52 17 60 45z" fill="#20c997"/>
  <path d="M134 110c34-2 56-18 66-48-35-4-59 10-73 41z" fill="#82e6c5"/>
  <path d="M122 139c-34 1-58-14-71-43 35-5 62 8 78 37z" fill="#25b786"/>
  <circle cx="166" cy="78" r="10" fill="#ffb020"/>
</svg>
)rawliteral";
