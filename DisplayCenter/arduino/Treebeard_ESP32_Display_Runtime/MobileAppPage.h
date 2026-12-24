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
      --panel-2: #1d2a35;
      --text: #f5f7fa;
      --muted: #8fa3ad;
      --accent: #20c997;
      --warn: #ffb020;
      --danger: #ff5a5f;
      --line: rgba(255,255,255,.11);
    }
    * { box-sizing: border-box; }
    body {
      margin: 0;
      min-height: 100vh;
      background: var(--bg);
      color: var(--text);
      font: 14px/1.35 system-ui, -apple-system, BlinkMacSystemFont, "Segoe UI", sans-serif;
    }
    header {
      position: sticky;
      top: 0;
      z-index: 3;
      background: rgba(14,20,27,.94);
      border-bottom: 1px solid var(--line);
      padding: 14px 14px 10px;
      backdrop-filter: blur(12px);
    }
    h1 {
      margin: 0;
      font-size: 21px;
      letter-spacing: 0;
    }
    .subhead {
      display: flex;
      gap: 8px;
      align-items: center;
      justify-content: space-between;
      color: var(--muted);
      margin-top: 4px;
      font-size: 12px;
    }
    main { padding: 14px; max-width: 880px; margin: 0 auto; }
    .tabs {
      display: grid;
      grid-template-columns: repeat(4, 1fr);
      gap: 8px;
      margin: 0 0 14px;
    }
    button, select, input {
      font: inherit;
      color: var(--text);
      background: var(--panel-2);
      border: 1px solid var(--line);
      border-radius: 8px;
    }
    button {
      min-height: 40px;
      padding: 8px 12px;
      font-weight: 650;
    }
    button.primary { background: var(--accent); color: #06231a; border-color: transparent; }
    button.ghost { background: transparent; color: var(--muted); }
    button.active { border-color: var(--accent); color: var(--accent); }
    .grid {
      display: grid;
      grid-template-columns: repeat(2, minmax(0, 1fr));
      gap: 10px;
    }
    .card {
      background: var(--panel);
      border: 1px solid var(--line);
      border-radius: 8px;
      padding: 10px;
      min-width: 0;
    }
    .card-head {
      display: flex;
      gap: 8px;
      align-items: flex-start;
      justify-content: space-between;
      margin-bottom: 9px;
    }
    .name {
      font-size: 15px;
      font-weight: 750;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .meta { color: var(--muted); font-size: 12px; margin-top: 1px; }
    .art {
      flex: 0 0 auto;
      width: 58px;
      text-align: right;
      color: var(--accent);
      font-size: 12px;
      font-weight: 700;
    }
    .art img {
      display: block;
      width: 48px;
      height: 48px;
      object-fit: contain;
      image-rendering: pixelated;
      margin-left: auto;
    }
    .art span {
      display: block;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
      margin-top: 2px;
    }
    .metric { margin-top: 8px; }
    .metric-row {
      display: flex;
      justify-content: space-between;
      color: var(--muted);
      font-size: 12px;
      margin-bottom: 4px;
    }
    .bar {
      position: relative;
      height: 9px;
      border-radius: 999px;
      background: #0a1015;
      overflow: hidden;
      border: 1px solid rgba(255,255,255,.08);
    }
    .fill {
      height: 100%;
      width: 0%;
      background: var(--accent);
      border-radius: inherit;
    }
    .fill.warn { background: var(--warn); }
    /* Matches the physical display's applyLowMoistureBlink() cadence exactly (500ms/500ms,
       full color <-> muted) so the "actually overdue, not just low" alert reads the same way
       on every surface. */
    .fill.danger { background: var(--danger); animation: moisture-flash 1s step-end infinite; }
    .fill.muted { background: var(--muted); }
    @keyframes moisture-flash {
      0%, 49% { background: var(--danger); }
      50%, 100% { background: var(--muted); }
    }
    /* Watering-threshold marker: a plant is "watered" toward the wet (100%/right) end of the
       bar, not at any fixed percent - the dotted line is the actual alert boundary. Below it,
       the fill itself renders danger-red (see moistureFillClass) - watering is overdue, not
       just "getting low". overflow:hidden on .bar clips this to stay inside the pill shape. */
    .water-line {
      position: absolute;
      top: -1px;
      bottom: -1px;
      width: 0;
      border-left: 2px dotted rgba(255,255,255,.55);
      z-index: 1;
    }
    /* The water-now range, a bracket under the meter from the overdue line to the watering
       line, on a region-calibrated sensor only. Mirrors drawWaterNowRange() in the sketch. */
    .water-now-range {
      position: relative;
      height: 4px;
      margin-top: 1px;
    }
    .water-now-range span {
      position: absolute;
      top: 0;
      bottom: 0;
      box-sizing: border-box;
      border: 2px solid var(--warn);
      border-top: 0;
    }
    form {
      display: grid;
      gap: 12px;
    }
    .editor-card {
      background: var(--panel);
      border: 1px solid var(--line);
      border-radius: 8px;
      padding: 12px;
    }
    .editor-head {
      display: flex;
      align-items: center;
      justify-content: space-between;
      gap: 10px;
      margin-bottom: 10px;
    }
    #editorList { display: grid; gap: 8px; }
    .plant-edit > summary, .plant-edit details > summary, .chart-help summary {
      cursor: pointer; padding: 10px 0; font-weight: 700; color: var(--accent);
    }
    .plant-edit > summary { color: var(--text); overflow-wrap: anywhere; }
    .plant-edit summary::marker, .chart-help summary::marker { color: var(--accent); }
    .plant-edit summary small { color: var(--muted); font-weight: 500; margin-left: 8px; }
    .plant-edit[open] { border-color: var(--accent); }
    .plant-edit .fields { grid-template-columns: repeat(2, minmax(0,1fr)); gap: 12px; }
    .plant-edit .fields .hidden { display: none; }
    .plant-edit .wide, .plant-edit details { grid-column: 1 / -1; }
    .plant-edit label, .plant-edit select, .plant-edit input { min-width: 0; font-size: 14px; }
    .plant-edit .auto-choice { display: flex; align-items: center; color: var(--text); gap: 10px; }
    .plant-edit input[type=checkbox] { width: 20px; height: 20px; accent-color: var(--accent); }
    .plant-edit details { border-top: 1px solid var(--line); }
    .plant-edit p, .chart-help, .chart-guide { font-size: 14px; line-height: 1.5; margin: 6px 0; }
    .plant-edit p, .chart-help p { color: var(--muted); }
    .plant-edit .reset-row { flex-wrap: wrap; }
    .plant-edit button[data-action=delete] { color: var(--danger); justify-self: start; }
    .editor-title { font-weight: 800; }
    .fields {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 9px;
    }
    label {
      display: grid;
      gap: 5px;
      color: var(--muted);
      font-size: 12px;
    }
    label.wide { grid-column: 1 / -1; }
    .fields .reset-row { grid-column: 1 / -1; display: flex; align-items: center; gap: 10px; }
    .fields .reset-row .editor-reset-status { color: var(--muted); font-size: 12px; }
    input, select {
      width: 100%;
      min-height: 38px;
      padding: 8px 9px;
    }
    .editor-art-preview {
      width: 54px;
      height: 54px;
      object-fit: contain;
      image-rendering: pixelated;
      justify-self: start;
      background: #0a1015;
      border: 1px solid var(--line);
      border-radius: 8px;
      padding: 3px;
    }
    .actions {
      position: sticky;
      bottom: 0;
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 8px;
      padding: 10px 0 env(safe-area-inset-bottom);
      background: rgba(14,20,27,.94);
      backdrop-filter: blur(12px);
    }
    .actions .primary { grid-column: 1 / -1; }
    .notice {
      min-height: 18px;
      color: var(--muted);
      font-size: 12px;
      margin: 8px 0 0;
    }
    .notice.warn { color: var(--warn); }
    .network-card {
      background: var(--panel);
      border: 1px solid var(--line);
      border-radius: 8px;
      padding: 12px;
      margin-bottom: 12px;
    }
    .network-row {
      display: grid;
      grid-template-columns: 1fr;
      gap: 9px;
    }
    .check-row {
      display: flex;
      align-items: flex-start;
      gap: 9px;
      margin: 10px 0 2px;
      color: var(--text);
      font-weight: 650;
    }
    .check-row input {
      width: 18px;
      height: 18px;
      margin: 1px 0 0;
      flex: 0 0 auto;
      accent-color: var(--accent);
    }
    .check-row span {
      display: block;
      color: var(--muted);
      font-size: 12px;
      font-weight: 500;
      margin-top: 2px;
    }
    .network-actions {
      display: grid;
      grid-template-columns: 1fr 1fr;
      gap: 8px;
      margin-top: 10px;
    }
    .claim-qr {
      display: grid;
      justify-items: center;
      gap: 6px;
      margin-top: 12px;
      padding: 12px;
      background: #0a1015;
      border: 1px solid var(--line);
      border-radius: 8px;
    }
    .claim-qr img {
      width: min(220px, 100%);
      aspect-ratio: 1;
      background: #fff;
      border-radius: 6px;
      padding: 8px;
    }
    .claim-qr .meta {
      max-width: 100%;
      overflow-wrap: anywhere;
      text-align: center;
      font-size: 11px;
    }
    .diag-list {
      display: grid;
      gap: 10px;
    }
    .diag-card {
      background: var(--panel);
      border: 1px solid var(--line);
      border-radius: 8px;
      padding: 12px;
    }
    .diag-head {
      display: flex;
      justify-content: space-between;
      gap: 10px;
      align-items: baseline;
      margin-bottom: 10px;
    }
    .diag-title {
      font-size: 15px;
      font-weight: 800;
      overflow: hidden;
      text-overflow: ellipsis;
      white-space: nowrap;
    }
    .pill {
      flex: 0 0 auto;
      border: 1px solid var(--line);
      border-radius: 999px;
      padding: 3px 8px;
      color: var(--muted);
      font-size: 12px;
      font-weight: 700;
    }
    .pill.good { color: var(--accent); border-color: rgba(32,201,151,.45); }
    .pill.warn { color: var(--warn); border-color: rgba(255,176,32,.45); }
    .pill.bad { color: var(--danger); border-color: rgba(255,90,95,.45); }
    .diag-grid {
      display: grid;
      grid-template-columns: repeat(2, minmax(0, 1fr));
      gap: 8px;
    }
    .diag-cell {
      background: #0a1015;
      border: 1px solid rgba(255,255,255,.07);
      border-radius: 8px;
      padding: 8px;
      min-width: 0;
    }
    .diag-label {
      color: var(--muted);
      font-size: 11px;
      margin-bottom: 2px;
    }
    .diag-value {
      font-size: 15px;
      font-weight: 800;
      white-space: nowrap;
      overflow: hidden;
      text-overflow: ellipsis;
    }
    .chart-card { margin-bottom: 12px; }
    .chart-head { display: flex; align-items: baseline; justify-content: space-between; gap: 8px; margin-bottom: 8px; }
    .chart-title { font-size: 13px; font-weight: 800; }
    .chart-latest { font-size: 12px; color: var(--muted); }
    .chart-head-actions { display: flex; align-items: center; justify-content: flex-end; gap: 8px; flex-wrap: wrap; }
    .chart-unit-toggle { display: inline-flex; gap: 4px; }
    .chart-unit-toggle button { min-height: 28px; padding: 3px 9px; border-radius: 6px; }
    .chart-wrap { position: relative; }
    svg.chart { width: 100%; height: auto; display: block; overflow: visible; }
    .chart-grid { stroke: var(--line); stroke-width: 1; }
    .chart-axis { fill: var(--muted); font-size: 10px; }
    .chart-crosshair { stroke: var(--muted); stroke-width: 1; opacity: 0; pointer-events: none; }
    .chart-tooltip {
      position: absolute;
      pointer-events: none;
      background: #000;
      color: #fff;
      font-size: 11px;
      padding: 5px 8px;
      border-radius: 6px;
      opacity: 0;
      transform: translate(-50%, -110%);
      white-space: nowrap;
      z-index: 5;
    }
    .chart-tooltip .tt-value { font-weight: 700; }
    .chart-tooltip .tt-time { color: #aaa; font-size: 10px; }
    .history-group { margin: 12px 0 4px; }
    .history-group > summary { cursor: pointer; font-weight: 700; font-size: 15px; list-style: none; padding: 8px 2px; }
    .history-group > summary::-webkit-details-marker { display: none; }
    .history-group > summary::before { content: "\25b8  "; color: var(--muted); }
    .history-group[open] > summary::before { content: "\25be  "; }
    .history-group-hint { font-weight: 400; font-size: 12px; color: var(--muted); margin-left: 6px; }
    .smoothing-panel { margin-top: 10px; border-top: 1px solid var(--line); padding-top: 10px; }
    .smoothing-panel summary { cursor: pointer; font-weight: 700; font-size: 13px; list-style: none; }
    .smoothing-panel summary::-webkit-details-marker { display: none; }
    .smoothing-panel summary::before { content: "\25b8  "; color: var(--muted); }
    .smoothing-panel[open] summary::before { content: "\25be  "; }
    .smoothing-sub { font-size: 11px; font-weight: 600; color: var(--muted); text-transform: uppercase; letter-spacing: .04em; margin: 12px 0 6px; }
    .smoothing-sub:first-of-type { margin-top: 10px; }
    .smoothing-grid { display: grid; grid-template-columns: 1fr 1fr; gap: 9px; }
    .smoothing-grid label { font-size: 11px; }
    .smoothing-grid input { min-height: 34px; padding: 6px 8px; }
    .smoothing-actions { display: flex; gap: 8px; margin-top: 10px; }
    .smoothing-actions button { flex: 1; }
    .chart-visibility-row { display: flex; gap: 8px; margin: 10px 0 4px; }
    .chart-visibility-row button { flex: 1; }
    /* ---- Bench tab: MSV3 bring-up probe instrument readout ---- */
    /* Engineering instrumentation, not plant data. Monospace + tabular numerals throughout so a
       digit changing never reflows the line - these values update ~4x/second. */
    .bench-card { margin-bottom: 12px; }
    .bench-top { display: flex; align-items: baseline; justify-content: space-between; gap: 8px; flex-wrap: wrap; }
    .bench-id { font-size: 15px; font-weight: 750 }
    .bench-dot { width: 9px; height: 9px; border-radius: 50%; background: var(--muted); display: inline-block; margin-right: 7px; }
    .bench-dot.live { background: var(--accent); }
    .bench-dot.stale { background: var(--danger); }
    .bench-badge { font-size: 11px; color: var(--muted); border: 1px solid var(--line); border-radius: 99px; padding: 2px 8px; margin-left: 6px; white-space: nowrap; }
    .bench-count {
      font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
      font-size: clamp(26px, 8vw, 40px); font-weight: 700; letter-spacing: -.01em;
      font-variant-numeric: tabular-nums; margin: 8px 0 2px;
    }
    .bench-count.novalue { color: var(--muted); font-size: clamp(18px, 5vw, 24px); }
    .bench-delta {
      font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
      font-size: 15px; color: var(--accent); font-variant-numeric: tabular-nums; min-height: 21px;
    }
    .bench-delta.neg { color: var(--warn); }
    .bench-stats { display: grid; grid-template-columns: repeat(auto-fit, minmax(84px, 1fr)); gap: 8px 12px; margin-top: 12px; }
    .bench-stat b {
      display: block; font-family: ui-monospace, SFMono-Regular, Menlo, Consolas, monospace;
      font-size: 13px; font-weight: 700; font-variant-numeric: tabular-nums;
    }
    .bench-stat span { color: var(--muted); font-size: 10px; text-transform: uppercase; letter-spacing: .05em; }
    .bench-actions { display: flex; gap: 8px; margin-top: 12px; }
    .bench-actions button { flex: 1; }
    .hidden { display: none; }
    @media (min-width: 700px) {
      main { max-width: 960px; }
      .grid { grid-template-columns: repeat(4, minmax(0, 1fr)); }
      .diag-list { grid-template-columns: repeat(2, minmax(0, 1fr)); }
      .network-row { grid-template-columns: 1fr 1fr; }
      .smoothing-grid { grid-template-columns: repeat(4, minmax(0, 1fr)); }
      .fields { grid-template-columns: 1.3fr .7fr 1fr 1fr; }
      label.wide { grid-column: auto; }
      .actions { grid-template-columns: .8fr .8fr 1.2fr; }
      .actions .primary { grid-column: auto; }
    }
  </style>
</head>
<body>
  <header>
    <h1 id="appTitle">Plant Monitoring Center</h1>
    <div class="subhead">
      <span id="statusText">Loading...</span>
      <span id="saveState"></span>
    </div>
  </header>
  <main>
    <div class="tabs">
      <button id="statusTab" class="active" type="button">Status</button>
      <button id="setupTab" type="button">Setup</button>
      <button id="diagnosticsTab" type="button">Diagnostics</button>
      <button id="historyTab" type="button">History</button>
      <button id="benchTab" type="button">Bench</button>
    </div>

    <section id="statusView">
      <div id="statusGrid" class="grid"></div>
    </section>

    <section id="setupView" class="hidden">
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="editor-title">Receiver WiFi</div>
            <div class="meta" id="wifiStatusText">Loading network...</div>
          </div>
          <button type="button" class="ghost" id="wifiRefreshButton">Refresh</button>
        </div>
        <div class="notice" id="wifiHelpText">Choose home WiFi below, or use local-only mode to keep editing from <span class="setup-ssid">the receiver's setup WiFi</span>.</div>
        <div class="network-row">
          <label>Network name
            <input id="wifiSsidInput" maxlength="63" autocomplete="off">
          </label>
          <label>Password
            <input id="wifiPasswordInput" type="password" maxlength="95" autocomplete="new-password">
          </label>
        </div>
        <label class="check-row">
          <input id="wifiLocalOnlyInput" type="checkbox">
          <div>
            Use without home WiFi
            <span>The receiver will keep broadcasting <span class="setup-ssid">its setup WiFi</span> and show the plant dashboard locally.</span>
          </div>
        </label>
        <div class="network-actions">
          <button type="button" class="ghost" id="wifiForgetButton">Forget WiFi</button>
          <button type="button" class="primary" id="wifiSaveButton">Save & Reboot</button>
        </div>
        <div class="notice" id="wifiNotice"></div>
      </section>
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="editor-title">Sound Alerts</div>
            <div class="meta">Startup chime and water-warning buzzer</div>
          </div>
        </div>
        <label class="check-row">
          <input id="soundEnabledInput" type="checkbox">
          <div>
            Play alert sounds
            <span>Startup chime, plus a soft two-note chime that repeats hourly while a plant stays critically low on water. Always silent from 8 pm to 10 am.</span>
          </div>
        </label>
        <label class="check-row">
          <div style="flex:1">
            Volume <b id="soundVolumeValue">--</b>
            <input id="soundVolumeInput" type="range" min="1" max="100" step="1" style="width:100%">
            <span>Plays the water chime when you let go, so you can hear the level.</span>
          </div>
        </label>
        <label class="check-row">
          <div style="flex:1">
            Startup sound
            <select id="soundStartupInput" style="width:100%"></select>
          </div>
        </label>
        <label class="check-row">
          <div style="flex:1">
            Water alert sound
            <select id="soundWaterInput" style="width:100%"></select>
          </div>
        </label>
        <div class="network-actions">
          <button type="button" class="ghost" id="soundPlayStartupButton">Play startup</button>
          <button type="button" class="ghost" id="soundTestButton">Play water alert</button>
        </div>
        <div class="notice" id="soundNotice"></div>
      </section>
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="editor-title">Screen Orientation</div>
            <div class="meta">For enclosures that mount the screen upside down</div>
          </div>
        </div>
        <label class="check-row">
          <input id="displayFlippedInput" type="checkbox">
          <div>
            Flip screen 180&deg;
            <span>Saved on this receiver only. Also on the display: long-press, then Flip screen.</span>
          </div>
        </label>
        <div class="notice" id="orientationNotice"></div>
      </section>
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="editor-title">Receiver Pairing</div>
            <div class="meta" id="claimStatusText">Loading receiver...</div>
          </div>
          <button type="button" class="ghost" id="claimRefreshButton">Refresh</button>
        </div>
        <div class="diag-grid">
          <div class="diag-cell">
            <div class="diag-label">Receiver ID</div>
            <div class="diag-value" id="receiverIdText">--</div>
          </div>
          <div class="diag-cell">
            <div class="diag-label">Claim Code</div>
            <div class="diag-value" id="claimCodeText">--</div>
          </div>
        </div>
        <div class="network-actions">
          <button type="button" class="ghost" id="copyReceiverIdButton">Copy ID</button>
          <button type="button" class="primary" id="copyClaimCodeButton">Copy Code</button>
        </div>
        <div class="network-actions">
          <button type="button" class="ghost" id="copyClaimUrlButton">Copy App Link</button>
          <button type="button" class="primary" id="openClaimUrlButton">Open App</button>
        </div>
        <div class="claim-qr hidden" id="claimQrBox">
          <img id="claimQrImage" alt="Receiver pairing QR code">
          <div class="meta" id="claimQrText"></div>
        </div>
        <div class="notice" id="claimNotice">Use the app link for one-scan household setup. The phone stores the household link after pairing.</div>
      </section>
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="editor-title">Cloud Status</div>
            <div class="meta" id="cloudStatusText">Loading cloud status...</div>
          </div>
          <button type="button" class="ghost" id="cloudRefreshButton">Refresh</button>
        </div>
        <div class="notice" id="cloudNotice">Cloud setup now happens automatically after WiFi connects.</div>
      </section>
      <form id="configForm">
        <label class="wide">
          Dashboard title
          <input id="titleInput" name="title" maxlength="32">
        </label>
        <div class="notice" id="configVersionText">Config version --</div>
        <p class="notice">Choose a plant to edit its settings. Match the probe number to the sensor in its pot.</p>
        <div id="editorList"></div>
        <div class="notice">Save within 15 minutes of restarting the receiver or saving your last change. If the time runs out, restart the receiver and try saving again.</div>
        <div class="actions">
          <button class="ghost" id="reloadButton" type="button">Reload</button>
          <button class="ghost" id="addPlantButton" type="button">Add Plant</button>
          <button class="primary" type="submit">Save to Display</button>
        </div>
      </form>
      <div class="notice" id="setupNotice"></div>
    </section>

    <section id="diagnosticsView" class="hidden">
      <div id="diagnosticsList" class="diag-list"></div>
      <div class="notice">RSSI below -90 dBm is edge-of-range. Missed packets are inferred from probe wake-counter gaps.</div>
    </section>

    <section id="historyView" class="hidden">
      <section class="network-card">
        <div class="network-row">
          <label>Probe
            <select id="historySensorSelect"></select>
          </label>
          <label>Range
            <select id="historyRangeSelect">
              <option value="6">Last 6 hours</option>
              <option value="24" selected>Last 24 hours</option>
              <option value="72">Last 3 days</option>
              <option value="168">Last 7 days</option>
              <option value="336">Last 14 days</option>
              <option value="720">Last 30 days</option>
              <option value="87600">All time</option>
              <option value="custom">Custom range...</option>
            </select>
          </label>
        </div>
        <!-- Extra alongside the presets above, not a replacement - lets you pin an exact
             historical window (e.g. 2026-10-29 through 2026-10-31) instead of only "last N
             hours/days through right now". Hidden unless "Custom range..." is selected. -->
        <div class="network-row hidden" id="historyCustomRangeRow">
          <label>From
            <input type="date" id="historyCustomStart">
          </label>
          <label>To
            <input type="date" id="historyCustomEnd">
          </label>
          <button type="button" class="ghost" id="historyCustomApply">Apply</button>
        </div>
        <div class="notice" id="historyNotice">Pulled from Supabase - requires cloud sync enabled on this receiver.</div>

        <details class="smoothing-panel" id="smoothingPanel">
          <summary>Smoothing (recomputed from raw, on the fly)</summary>
          <div class="notice">Both charts are recomputed from the loaded raw signal in your browser; nothing is re-flashed or refetched. The receiver itself has shown readings unsmoothed since 2026-12-11; these defaults are its former display filter, kept here for comparison, and use this sensor's current learned calibration span when available. This is a window-local simulation: filter state before the selected range and receiver reboot boundaries are not present in history, so it does not claim to reconstruct the originally displayed line exactly.</div>

          <div class="smoothing-sub">Moisture</div>
          <div class="smoothing-grid">
            <label>Robust center window (odd packets)
              <input type="number" id="smCenterWindowPackets" min="3" max="31" step="2">
            </label>
            <label>Center tracking (EMA alpha)
              <input type="number" id="smMoistureAlpha" min="0.01" max="1" step="0.025">
            </label>
            <label>Watering trigger (x noise)
              <input type="number" id="smNoiseWateringMult" min="0" step="0.5">
            </label>
            <label>Watering trigger (% of span)
              <input type="number" id="smWateringSpanPct" min="0" step="1">
            </label>
            <label>Max tracking step (% of span)
              <input type="number" id="smMaxStepSpanPct" min="0.1" step="0.5">
            </label>
            <label>Watering confirm (packets)
              <input type="number" id="smConfirmPackets" min="1" step="1">
            </label>
          </div>

          <div class="smoothing-sub">Battery</div>
          <div class="smoothing-grid">
            <label>Smoothing (EMA alpha)
              <input type="number" id="smBatteryAlpha" min="0.01" max="1" step="0.01">
            </label>
          </div>

          <div class="smoothing-actions">
            <button type="button" class="ghost" id="smoothingResetButton">Reset to firmware defaults</button>
          </div>
        </details>

        <!-- Applies to every chart below that draws a raw/smoothed pair (Moisture, and the
             experimental temperature-compensated FDC chart) - single-line charts are unaffected.
             At least one of the two always stays on; see toggleChartSeries(). -->
        <div class="chart-visibility-row">
          <button type="button" class="ghost" id="toggleSmoothedButton">Hide smoothed</button>
          <button type="button" class="ghost" id="toggleRawButton">Hide raw</button>
        </div>
      </section>

      <!-- 2026-12-15 (maintainer: "i want to see this new moisture value at the top of the history tab"): the
           MSV4 card's water left, from the cloud with the drying rate (plant-dashboard water-left-history.ts). -->
      <section class="network-card chart-card hidden" id="historyWaterLeftSection">
        <div class="chart-head">
          <div class="chart-title">Water left</div>
          <div class="chart-latest" id="historyWaterLeftLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyWaterLeftChart" aria-label="Estimated water left in the soil over time"></svg>
          <div class="chart-tooltip" id="historyWaterLeftTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <p class="chart-guide">The lower the blue line, the drier the soil. Green lines mark detected waterings.</p>
        <details class="chart-help">
          <summary>What does 100% mean?</summary>
          <p>100% is this pot's usual level after watering and draining: the middle of its last three waterings. A wetter watering can go above 100% on the chart. The plant card stops at 100%.</p>
          <p>When that usual level changes, the chart adjusts earlier estimates to match. A dashed gray line shows when the probe went into the soil.</p>
        </details>
      </section>

      <!-- 2026-12-15 (maintainer: "make watering rate metric a different color and have it at the top with the water
           left level as the top 2 things and then take temp out and put that as 3rd"). -->
      <section class="network-card chart-card hidden" id="historyDryingSection">
        <div class="chart-head">
          <div class="chart-title">Drying speed</div>
          <div class="chart-latest" id="historyDryingLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyDryingChart" aria-label="Drying speed as a percent of the fastest speed since watering"></svg>
          <div class="chart-tooltip" id="historyDryingTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
        <div id="historyDryingSignal"></div>
        <p class="chart-guide">At 50%, the soil is drying half as fast as its fastest day since watering.</p>
        <details class="chart-help">
          <summary>When will I see WATER NOW?</summary>
          <p id="historyReminderHelp">Your plant card shows the current reminder. A watering timer uses days since watering.</p>
          <p>The shaded area shows when the probe is measuring its first drying speed. This takes about 2 days after each watering.</p>
        </details>
      </section>

      <!-- 2026-12-15 (maintainer): third from the top, out of the Device group. On MSV4 this is the blade-tip
           thermistor (the water left and the rate are temperature-sensitive), on MSV3 the die.
           MSV3-only text below is the original note: board_temp_quarter_c (nRF52840 on-die temperature, quarter-degree C)
           is nullable and absent from every MSV2 probe and from MSV3 probes still on
           pre-diagnostics firmware, so this card starts hidden and only appears once
           renderHistoryFromCache() finds at least one non-null reading for the selected
           probe. Raw/uncompensated - see MSV3_SOFTWARE_TEMPERATURE_TANK_REFERENCE_2026-08-25.md. -->
      <section class="network-card chart-card hidden" id="historyTempSection">
        <div class="chart-head">
          <div class="chart-title" id="historyTempTitle">Board (die) temperature</div>
          <div class="chart-latest" id="historyTempLatest"></div>
        </div>
        <div class="chart-wrap">
          <svg class="chart" id="historyTempChart"></svg>
          <div class="chart-tooltip" id="historyTempTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
        </div>
      </section>

      <!-- 2026-12-15 (maintainer: "This is a lot of plots now, can we orginize them into dropdowns, like raw and
           metrics?"): every chart below sits in one of three groups. A group hides itself while none of its
           charts apply to the selected probe (updateHistoryGroups), and remembers open/closed per browser. -->
      <details class="history-group" id="historyGroupMetrics" open>
        <summary>Metrics <span class="history-group-hint">derived values: moisture, corrected readings</span></summary>
        <section class="network-card chart-card">
          <div class="chart-head">
            <div class="chart-title">Moisture (oscillator, higher = wetter)</div>
            <div class="chart-latest" id="historyMoistureLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMoistureChart"></svg>
            <div class="chart-tooltip" id="historyMoistureTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <section class="network-card chart-card hidden" id="historyMsv4Rsoil25Section">
          <div class="chart-head">
            <div class="chart-title">Soil resistance corrected to 25 °C (2 %/°C, tip temperature)</div>
            <div class="chart-latest" id="historyMsv4Rsoil25Latest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4Rsoil25Chart"></svg>
            <div class="chart-tooltip" id="historyMsv4Rsoil25Tooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- Receiver-side model output stored independently from every raw input. The database
             value is ln(Cconnected/Cbare) in parts per million; rendering converts it back to the
             same "% capacitance above bare" units as the raw reference-normalized chart so the
             amount of daily-cycle rejection can be compared directly. -->
        <section class="network-card chart-card hidden" id="historyTemperatureCompensatedSection">
          <div class="chart-head">
            <div class="chart-title">Temperature-compensated FDC + 12 h EWMA moisture trend (experimental)</div>
            <div class="chart-latest" id="historyTemperatureCompensatedLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyTemperatureCompensatedChart"></svg>
            <div class="chart-tooltip" id="historyTemperatureCompensatedTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- MSV3-only experimental derived observable. This is calculated from the connected
             and bare counts carried by the SAME history row; never construct it by dividing
             independently averaged/interpolated chart series. The squared ratio follows from
             the FDC resonant-tank transfer function and cancels multiplicative reference-clock
             and inductor drift to first order. It is not volumetric water content and does not
             remove soil's own temperature/conductivity response, so the production moisture,
             alerts, smoothing and calibration remain deliberately unchanged. -->
        <section class="network-card chart-card hidden" id="historyFdcReferenceSection">
          <div class="chart-head">
            <div class="chart-title">Bare-reference normalized FDC (experimental, higher = wetter)</div>
            <div class="chart-latest" id="historyFdcReferenceLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyFdcReferenceChart"></svg>
            <div class="chart-tooltip" id="historyFdcReferenceTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- MSV4-only (moisture_scale 4), same hidden-until-seen convention as the MSV3 cards
             above. An MSV4 row reuses three columns for different quantities: raw_fdc_counts is
             soil resistance in 0.1 ohm, board_temp_quarter_c is the blade-tip NTC, and
             bare_tank_fdc_counts packs Cm / Cp / fit residual (see msv4Diagnostics() in the
             script; from probe application 262152 the word carries Cd above bit 32 in place of
             Cp, which that firmware no longer sends), and
             raw_moisture_khz is the nRF52840 die temperature in quarter-degrees (262150 onward).
             A saturated resistance (4,000,000) is a ceiling meaning "nothing conducting", so it
             is never drawn as a value, and Cm is not drawn for those rows either. The MSV3 cards above skip MSV4 rows for that reason. Packet layout and the
             column mapping: MSV4/docs/MSV4_PRODUCTION_FIRMWARE_2026-10-06.md. -->
        <section class="network-card chart-card hidden" id="historyMsv4CoupledSection">
          <div class="chart-head">
            <div class="chart-title">EXPERIMENTAL moisture reading: soil-coupled capacitance (Cm + Cd − this probe's Cd in air, so air reads about 0 pF; not yet tested against a watering)</div>
            <div class="chart-latest" id="historyMsv4CoupledLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4CoupledChart"></svg>
            <div class="chart-tooltip" id="historyMsv4CoupledTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>
      </details>

      <details class="history-group" id="historyGroupRaw">
        <summary>Raw signals <span class="history-group-hint">what the probe measured, uncorrected</span></summary>
        <section class="network-card chart-card hidden" id="historyMsv4RsoilSection">
          <div class="chart-head">
            <div class="chart-title">Soil resistance, as measured (lower = wetter)</div>
            <div class="chart-latest" id="historyMsv4RsoilLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4RsoilChart"></svg>
            <div class="chart-tooltip" id="historyMsv4RsoilTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <section class="network-card chart-card hidden" id="historyMsv4CdSection">
          <div class="chart-head">
            <div class="chart-title">Direct plate capacitance Cd (measured on every sweep, in air too; rises with anything on or near the blade)</div>
            <div class="chart-latest" id="historyMsv4CdLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4CdChart"></svg>
            <div class="chart-tooltip" id="historyMsv4CdTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <section class="network-card chart-card hidden" id="historyMsv4CmSection">
          <div class="chart-head">
            <div class="chart-title">Interface capacitance Cm (soil contact quality, not moisture)</div>
            <div class="chart-latest" id="historyMsv4CmLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4CmChart"></svg>
            <div class="chart-tooltip" id="historyMsv4CmTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- The probe's own residual (a share of the drive voltage) had a card here until
             2026-10-10. Removed at the maintainer's word: it rises when wetter soil loads the probe
             harder, so it does not compare between dry and wet. The value is still decoded
             (msv4Diagnostics().residualPercent) because the card below is made from it. -->
        <section class="network-card chart-card hidden" id="historyMsv4RelativeResidualSection">
          <div class="chart-head">
            <div class="chart-title">Fit residual as a share of the electrode signal (how much of what the electrodes add the model fails to match; comparable between dry and wet; lower = better)</div>
            <div class="chart-latest" id="historyMsv4RelativeResidualLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4RelativeResidualChart"></svg>
            <div class="chart-tooltip" id="historyMsv4RelativeResidualTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <section class="network-card chart-card hidden" id="historyMsv4CpSection">
          <div class="chart-head">
            <div class="chart-title">Sense-node Cp: a calibration constant, not a soil reading (older probe firmware only; newer firmware reports it in its device information instead)</div>
            <div class="chart-latest" id="historyMsv4CpLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4CpChart"></svg>
            <div class="chart-tooltip" id="historyMsv4CpTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- MSV3-only, same nullable/hidden-until-seen convention as historyTempSection above.
             raw_fdc_counts (moisture-connected, present since migration 029/037) - see
             MSV3_MULTI_DAY_FDC_DRIFT_FOLLOWUP_2026-08-28.md. Own auto-scaled axis rather than
             overlaying on the bare-tank chart below: the two run ~4M counts apart (electrodes
             in parallel vs. disconnected), so a shared axis would flatten both lines' actual
             (much smaller) day-to-day drift into a nearly invisible sliver. Compare this
             chart's shape against the bare-tank and temperature charts by eye instead. -->
        <section class="network-card chart-card hidden" id="historyRawFdcSection">
          <div class="chart-head">
            <div class="chart-title">Raw FDC counts (moisture-connected)</div>
            <div class="chart-latest" id="historyRawFdcLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyRawFdcChart"></svg>
            <div class="chart-tooltip" id="historyRawFdcTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- MSV3-only. bare_tank_fdc_counts (EC-check mux codes 2/3, electrodes disconnected,
             oscillating on L2/C17 alone) - present since migration 035, only taken on
             advertising wakes so this is naturally sparser than the raw-FDC chart above.
             See MSV3_SOFTWARE_TEMPERATURE_TANK_REFERENCE_2026-08-25.md for the reserved
             Cconnected/Cbare = (Dbare/Dconnected)^2 compensation formula this chart exists to
             let you eyeball before trusting. -->
        <section class="network-card chart-card hidden" id="historyBareTankSection">
          <div class="chart-head">
            <div class="chart-title">Bare-tank FDC reference (disconnected mux)</div>
            <div class="chart-latest" id="historyBareTankLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyBareTankChart"></svg>
            <div class="chart-tooltip" id="historyBareTankTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>
      </details>

      <details class="history-group" id="historyGroupDevice">
        <summary>Device <span class="history-group-hint">battery, board temperature, signal</span></summary>
        <section class="network-card chart-card">
          <div class="chart-head">
            <div class="chart-title">Battery</div>
            <div class="chart-head-actions">
              <div class="chart-latest" id="historyBatteryLatest"></div>
              <div class="chart-unit-toggle" role="group" aria-label="Battery chart units">
                <button type="button" class="ghost active" id="historyBatteryPercentButton" aria-pressed="true">%</button>
                <button type="button" class="ghost" id="historyBatteryMvButton" aria-pressed="false">mV</button>
              </div>
            </div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyBatteryChart"></svg>
            <div class="chart-tooltip" id="historyBatteryTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <section class="network-card chart-card hidden" id="historyMsv4DieTempSection">
          <div class="chart-head">
            <div class="chart-title">Board (die) temperature (nRF52840, at the board end, not the soil)</div>
            <div class="chart-latest" id="historyMsv4DieTempLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyMsv4DieTempChart"></svg>
            <div class="chart-tooltip" id="historyMsv4DieTempTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>

        <!-- Every probe generation: rssi has been in history since migration 013. -->
        <section class="network-card chart-card hidden" id="historyRssiSection">
          <div class="chart-head">
            <div class="chart-title">Signal strength at the receiver</div>
            <div class="chart-latest" id="historyRssiLatest"></div>
          </div>
          <div class="chart-wrap">
            <svg class="chart" id="historyRssiChart"></svg>
            <div class="chart-tooltip" id="historyRssiTooltip"><div class="tt-value"></div><div class="tt-time"></div></div>
          </div>
        </section>
      </details>
    </section>

    <!-- Bench: MSV3 bring-up probes. A DIFFERENT DATA SOURCE from every other tab here.
         Those read /data, which carries plant sensors only. This reads /bench-data, which carries
         probes advertising the "MSV3" bench magic - deliberately dropped by the dashboard so a
         board on a desk can never contribute a reading to a plant's history. Keep the two apart:
         nothing in this section may read `readings` and nothing elsewhere may read benchProbes. -->
    <section id="benchView" class="hidden">
      <section class="network-card">
        <div class="editor-head">
          <div>
            <div class="name">Bench probes</div>
            <div class="meta" id="benchStatus">connecting...</div>
          </div>
        </div>
        <div class="notice">
          Raw FDC2214 instrument readout for probes running <code>MSV3_Probe_Bringup_Test</code>.
          These are NOT plant sensors and never reach history or the cloud. A probe appears
          continuously only while it is in <code>bench on</code>; an idle one shows up for about
          five seconds a minute during its OTA window.
        </div>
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
    let cloudInfo = null;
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
    // physical display's moistureHealthColor()/slotNeedsBlink()/drawBar() exactly - see
    // scripts/verify_moisture_alert_thresholds.mjs.
    const MOISTURE_WATER_LINE_PCT = 0;
    const MOISTURE_DANGER_PCT = -21;
    const MOISTURE_BAR_NEGATIVE_WIDTH_PCT = 30;
    const moistureFillClass = (p) => p == null ? "muted" : p <= MOISTURE_DANGER_PCT ? "danger" : p < MOISTURE_WATER_LINE_PCT ? "warn" : "";
    // The bar can't render negative width, so 0-100 (pct()'s unchanged dry-to-wet range)
    // occupies the right (100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT)% of the bar's width; the
    // left MOISTURE_BAR_NEGATIVE_WIDTH_PCT% is a fixed, finite strip for the open-ended
    // negative range to render into before the bar goes fully empty ("goes off the end of
    // the bar and can't be displayed anymore") - the number itself (pct()) stays unclamped.
    // Mirrors drawBar()'s barPct calculation in Treebeard_ESP32_Display_Runtime.ino exactly.
    const barPercent = (p) => {
      if (p == null) return 0;
      const positiveSpan = 100 - MOISTURE_BAR_NEGATIVE_WIDTH_PCT;
      return Math.max(0, Math.min(100, MOISTURE_BAR_NEGATIVE_WIDTH_PCT + (p * positiveSpan) / 100));
    };
    const labelFor = (pairs, value) => (pairs.find((p) => p[0] === value) || [value, value])[1];
    const artSrc = (value) => artImages[value] || artImages.sprout_pot;
    const artPreview = (value, className = "") => `<img class="${className}" src="${artSrc(value)}" alt="">`;
    const bootTimeLabel = (ms) => ms ? `${Math.round(Number(ms) / 1000)}s after boot` : "never";

    function setTab(name) {
      $("statusView").classList.toggle("hidden", name !== "status");
      $("setupView").classList.toggle("hidden", name !== "setup");
      $("diagnosticsView").classList.toggle("hidden", name !== "diagnostics");
      $("historyView").classList.toggle("hidden", name !== "history");
      $("benchView").classList.toggle("hidden", name !== "bench");
      $("statusTab").classList.toggle("active", name === "status");
      $("setupTab").classList.toggle("active", name === "setup");
      $("diagnosticsTab").classList.toggle("active", name === "diagnostics");
      $("historyTab").classList.toggle("active", name === "history");
      $("benchTab").classList.toggle("active", name === "bench");
      // Bench polls at 2Hz, which is far faster than loadReadings()' 3s cadence. Start it only
      // while the tab is actually visible and stop it on the way out - the receiver serves this
      // from the same single-threaded loop that drives the display and the cloud uploader, so an
      // always-on 2Hz poll would be a permanent tax for a tab nobody is looking at.
      if (name === "bench") startBenchPolling();
      else stopBenchPolling();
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
          '<section class="network-card"><div class="notice">No bring-up probe is advertising. ' +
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

        return `<section class="network-card bench-card" data-id="${p.sensorId}">` +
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

    async function loadConfig() {
      const response = await fetch("/ui", { cache: "no-store" });
      config = await response.json();
      config.cards = Array.isArray(config.cards) ? config.cards : [];
      $("appTitle").textContent = config.title || "Plant Monitoring Center";
      $("titleInput").value = config.title || "";
      renderConfigMeta();
      renderEditors();
      renderStatus();
      renderDiagnostics();
    }

    async function loadReadings() {
      // Self-contained try/catch: this runs on a 3s setInterval with no outer catch, so
      // an unhandled rejection here (WiFi hiccup, receiver reboot) would otherwise leave
      // statusText frozen on the last successful "Updated HH:MM:SS" forever, looking
      // live when it silently isn't.
      try {
        const response = await fetch("/data", { cache: "no-store" });
        if (!response.ok) throw new Error("HTTP " + response.status);
        const data = await response.json();
        readings = {};
        (data.sensors || []).forEach((sensor) => readings[sensor.sensor] = sensor);
        $("statusText").textContent = "Updated " + new Date().toLocaleTimeString([], { hour: "numeric", minute: "2-digit", second: "2-digit" });
        renderStatus();
        renderDiagnostics();
      } catch (error) {
        $("statusText").textContent = "Connection lost - retrying...";
      }
    }

    async function loadWifi() {
      const response = await fetch("/wifi", { cache: "no-store" });
      if (!response.ok) throw new Error("HTTP " + response.status);
      wifiInfo = await response.json();
      renderWifi();
    }

    // The setup network's name comes from the firmware (AP_SSID, served as /wifi's setupSsid),
    // never a literal here, so renaming it is one line in the sketch. It was MSV2-Display until
    // build rename-pass2-v3 (2026-11-20).
    function setupSsidName() {
      return (wifiInfo && wifiInfo.setupSsid) || "the receiver's setup WiFi";
    }

    function renderWifi() {
      if (!wifiInfo) return;
      document.querySelectorAll(".setup-ssid").forEach((el) => { el.textContent = setupSsidName(); });
      const mode = wifiInfo.networkMode || "unknown";
      const ip = wifiInfo.ip || "--";
      const configured = wifiInfo.configuredSsid || "";
      const connected = wifiInfo.connectedSsid || "";
      const localOnly = Boolean(wifiInfo.localOnly);
      $("wifiSsidInput").value = configured || connected || "";
      $("wifiLocalOnlyInput").checked = localOnly;
      $("wifiStatusText").textContent = `${mode === "station" ? "home WiFi" : mode === "local-only" ? "local-only" : "setup WiFi"} / ${ip}${connected ? " / " + connected : ""}`;
      $("wifiHelpText").textContent = localOnly
        ? `Local-only mode is on. Your phone must join ${setupSsidName()} to edit this receiver. Uncheck it and enter home WiFi anytime.`
        : mode === "station"
          ? `Connected to home WiFi${connected ? ": " + connected : ""}. Leave this alone unless you want to move the receiver to a different network.`
          : `${wifiInfo.joinProblem ? wifiInfo.joinProblem + ". It must be a 2.4 GHz network. " : ""}Choose your home WiFi below, or check local-only mode to use ${setupSsidName()} without connecting to home WiFi.`;
      updateWifiControls();
    }

    function updateWifiControls() {
      const localOnly = $("wifiLocalOnlyInput").checked;
      $("wifiSsidInput").disabled = localOnly;
      $("wifiPasswordInput").disabled = localOnly;
      $("wifiSaveButton").textContent = localOnly ? "Use Local Only" : "Save & Reboot";
      if (localOnly) {
        $("wifiPasswordInput").value = "";
      }
    }

    async function loadClaim() {
      const response = await fetch("/claim", { cache: "no-store" });
      if (!response.ok) throw new Error("HTTP " + response.status);
      claimInfo = await response.json();
      renderClaim();
    }

    function renderClaim() {
      if (!claimInfo) return;
      $("receiverIdText").textContent = claimInfo.receiverId || "--";
      $("claimCodeText").textContent = claimInfo.claimCode || "--";
      $("claimStatusText").textContent = `${claimInfo.networkMode || "local"} / ${claimInfo.ip || "--"}`;
      renderClaimQr();
      $("claimNotice").textContent = claimInfo.claimUrl
        ? "Scan the QR code with your phone camera to link this receiver."
        : "Receiver ID and claim code are ready.";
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

    async function loadCloud() {
      const response = await fetch("/cloud", { cache: "no-store" });
      if (!response.ok) throw new Error("HTTP " + response.status);
      cloudInfo = await response.json();
      renderCloud();
    }

    function renderCloud() {
      if (!cloudInfo) return;
      const tokenText = cloudInfo.hasApiToken ? "token saved" : "no token";
      const upload = cloudInfo.upload || {};
      const configPull = cloudInfo.configPull || {};
      const bootstrap = cloudInfo.bootstrap || {};
      const httpText = upload.lastHttpStatus ? `HTTP ${upload.lastHttpStatus}` : "no upload yet";
      const pullText = configPull.lastHttpStatus ? `config HTTP ${configPull.lastHttpStatus}` : "no config pull yet";
      $("cloudStatusText").textContent = `${cloudInfo.enabled ? "auto sync on" : "auto sync pending"} / ${tokenText} / ${httpText} / ${pullText}`;
      const lastSuccess = `Last success: ${bootTimeLabel(upload.lastSuccessMs)}`;
      const lastAttempt = `last attempt: ${bootTimeLabel(upload.lastAttemptMs)}`;
      const error = upload.lastError ? ` / ${upload.lastError}` : "";
      const bootstrapText = bootstrap.lastHttpStatus ? `Bootstrap HTTP ${bootstrap.lastHttpStatus}` : "Bootstrap waiting for WiFi";
      const pullError = configPull.lastError ? ` / config: ${configPull.lastError}` : "";
      $("cloudNotice").textContent = cloudInfo.enabled
        ? `${lastSuccess}; ${lastAttempt}${error}${pullError}`
        : `${bootstrapText}. The receiver bootstraps cloud upload and config pull automatically after WiFi setup.`;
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
      const response = await fetch("/sound", { cache: "no-store" });
      if (!response.ok) throw new Error("HTTP " + response.status);
      soundInfo = await response.json();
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
    }

    // Volume saves on release and plays the chime at the new level; the button replays it.
    async function postSound(body, okText) {
      const response = await fetch("/sound", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify(body)
      });
      if (!response.ok) {
        $("soundNotice").textContent = "Save failed: " + (await parseErrorText(response));
        return;
      }
      const reply = await response.json().catch(() => ({}));
      if (reply.played === false) okText = okText.startsWith("Playing") ? "Not played" : okText.replace(/\.$/, "");
      $("soundNotice").textContent = reply.played === false ? okText + ": the receiver is silent from 8 pm to 10 am." : okText;
    }

    // Saves immediately on toggle, same pattern as wifiLocalOnlyInput's checkbox - no
    // separate save button for a single on/off setting.
    async function saveSound() {
      const enabled = $("soundEnabledInput").checked;
      const response = await fetch("/sound", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ enabled })
      });
      if (!response.ok) {
        $("soundEnabledInput").checked = !enabled;
        $("soundNotice").textContent = "Save failed: " + (await parseErrorText(response));
        return;
      }
      $("soundNotice").textContent = enabled ? "Alert sounds on." : "Alert sounds muted.";
    }

    // Non-fatal on purpose: a missing orientation reading must not stop the rest of the page
    // (WiFi setup in particular) from loading.
    async function loadOrientation() {
      try {
        const response = await fetch("/orientation", { cache: "no-store" });
        if (!response.ok) throw new Error("HTTP " + response.status);
        const info = await response.json();
        $("displayFlippedInput").checked = Boolean(info.flipped);
      } catch (error) {
        $("orientationNotice").textContent = "Could not read orientation: " + (error.message || String(error));
      }
    }

    async function saveOrientation() {
      const flipped = $("displayFlippedInput").checked;
      const response = await fetch("/orientation", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ flipped })
      });
      if (!response.ok) {
        $("displayFlippedInput").checked = !flipped;
        $("orientationNotice").textContent = "Save failed: " + (await parseErrorText(response));
        return;
      }
      $("orientationNotice").textContent = flipped ? "Screen flipped." : "Screen in normal orientation.";
    }

    function renderConfigMeta() {
      const meta = config?._meta || {};
      const version = meta.version == null ? "--" : meta.version;
      const source = meta.updatedBy || "unknown";
      $("configVersionText").textContent = `Config v${version} / ${source}`;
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

    // Shared by every save/mutate action's error path (saveWifi/forgetWifi/saveConfig)
    // so a non-OK response (most commonly the admin session's 401 JSON body, e.g.
    // {"error":"admin session expired - power-cycle to reconfigure"}) always renders as
    // its readable "error" field instead of the raw JSON text landing in the UI verbatim.
    async function parseErrorText(response) {
      const bodyText = await response.text();
      try {
        return JSON.parse(bodyText).error || bodyText;
      } catch (parseErr) {
        return bodyText; // not JSON - fall back to the raw response text
      }
    }

    async function saveWifi() {
      const ssid = $("wifiSsidInput").value.trim();
      const password = $("wifiPasswordInput").value;
      const localOnly = $("wifiLocalOnlyInput").checked;
      if (!localOnly && !ssid) {
        $("wifiNotice").textContent = "Network name is required.";
        return;
      }
      $("wifiNotice").textContent = localOnly ? "Saving local-only mode. Receiver will reboot..." : "Saving WiFi. Receiver will reboot...";
      const response = await fetch("/wifi", {
        method: "POST",
        headers: { "Content-Type": "application/json" },
        body: JSON.stringify({ ssid, password, localOnly })
      });
      if (!response.ok) {
        $("wifiNotice").textContent = "Save failed: " + (await parseErrorText(response));
        return;
      }
      $("wifiPasswordInput").value = "";
      $("wifiNotice").textContent = localOnly
        ? `Saved. The receiver is rebooting and will keep using ${setupSsidName()} for local editing.`
        : "Saved. The receiver is rebooting. Reconnect your phone to home WiFi and watch the receiver screen for the plant dashboard.";
    }

    async function forgetWifi() {
      $("wifiNotice").textContent = "Forgetting WiFi. Receiver will reboot into setup mode...";
      const response = await fetch("/wifi", { method: "DELETE" });
      if (!response.ok) {
        $("wifiNotice").textContent = "Forget failed: " + (await parseErrorText(response));
        return;
      }
      $("wifiPasswordInput").value = "";
      $("wifiNotice").textContent = `Forgotten. After reboot, connect your phone to ${setupSsidName()} to set up WiFi again.`;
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

    // "water in 4d" / "water in 5h" from the last detected watering; null when it is not known.
    function waterTimerLeftText(days, autoCal) {
      let sinceH = null;
      if (autoCal.lastWateredAtMs != null && autoCal.lastWateredAtMs > 0) sinceH = (Date.now() - autoCal.lastWateredAtMs) / 3600000;
      else if (autoCal.daysSinceLastWatering != null && autoCal.daysSinceLastWatering >= 0) sinceH = autoCal.daysSinceLastWatering * 24;
      if (sinceH == null) return null;
      const left = days * 24 - sinceH;
      if (!(left > 0)) return null;
      return left < 24 ? "Water in " + Math.max(1, Math.ceil(left)) + "h" : "Water in " + Math.round(left / 24) + "d";
    }

    function renderStatus() {
      if (!config) return;
      $("statusGrid").innerHTML = config.cards.map((card) => {
        const reading = readings[card.sensor] || {};
        const autoCal = reading.autoCal || null;
        const autoEnabled = Boolean(card.moisture?.auto);
        const temperatureCompensation = ["off", "learning", "active"].includes(
          card.moisture?.temperatureCompensation)
          ? card.moisture.temperatureCompensation
          : "learning";
        const battPct = reading.batteryPercent == null ? null : Number(reading.batteryPercent);

        // Not enough history yet (see msv2_read_sensor_auto_calibration's ready gate)?
        // Fall back to the manually-configured/preset range as a working estimate -
        // unlike the old stale-scale bug, this range is on the CURRENT sensing scale
        // (set by the user, or a preset, after today's calibration fixes), so it's a
        // reasonable number to show rather than nothing. Once ready, the learned range
        // takes over automatically.
        const autoReady = Boolean(autoEnabled && autoCal && autoCal.ready);
        const learning = autoEnabled && !autoReady;
        const dry = autoReady ? autoCal.dryBound : Number(card.moisture?.dry ?? card.dry ?? 120);
        const wet = autoReady ? autoCal.wetBound : Number(card.moisture?.wet ?? card.wet ?? 175);
        // Once calibrated, show percent instead of the raw sensor value as a visual
        // "calibration done" signal (mirrors the physical display - see
        // docs/STATUS_HANDOFF.md's redesign item 5). moistPct is already signed (pct() is
        // unclamped below zero) - metric()/barPercent() handle turning it into bar width.
        // No percent, colour or advice from a reading too old to act on, as on the physical display:
        // the receiver decides (moistureStale(), which ignores failed measurements); older firmware
        // does not send it.
        const moistureStale = reading.moistureStale === true;
        // Not learned yet, or disturbed after learning (autoCal.uncertain): no percent, colour or
        // advice, as on the physical display; a manual range is not this pot's.
        const uncertain = autoEnabled && !autoReady && autoCal?.uncertain === true;
        const outOfSoil = autoEnabled && !autoReady && autoCal?.outOfSoil === true;
        const moistPct = moistureStale || learning ? null : pct(reading.moisture, dry, wet);
        // A region-calibrated sensor (autoCal.region, the cloud's water-now region) says so below
        // its watering line, as the physical display does (formatMoistureText() in the sketch).
        const waterNow = autoReady && autoCal.region === true && moistPct != null && moistPct < MOISTURE_WATER_LINE_PCT;
        // 2026-12-17: a card on the watering timer (moisture.waterDays) shows the time left to its next
        // watering, from the last detected watering, as the physical display does (formatWaterTimer()).
        const timerDays = waterDaysFor(card);
        const timerLeft = timerDays && autoReady && autoCal.region === true && !waterNow ? waterTimerLeftText(timerDays, autoCal) : null;
        const moistValueText = reading.moisture == null ? "--" : moistureStale ? "No recent reading" :
          outOfSoil ? "Not in soil" : uncertain ? "Timing uncertain" : learning ? "Learning" : waterNow ? "Water now" :
          timerLeft ? timerLeft : (autoReady && moistPct != null ? moistPct + "%" : String(reading.moisture));
        const metricName = timerDays ? `Watering timer (every ${timerDays} d)` : learning && !outOfSoil ? "Moisture (learning)" : "Moisture";
        const moistureMetric = metric(metricName, moistValueText, moistPct, false, true, autoReady && autoCal.region === true);
        const wateredNote = autoReady ? (waterNow && autoCal.soonerThanUsual === true
          ? "sooner than usual: " : "") + (wateredAgoText(autoCal.lastWateredAtMs) || "") || null : null;
        const trendNote = autoReady && autoCal.dryBoundTrendingLower;
        const tempCompState = reading.temperatureCompensation || null;
        const tempCompNote = tempCompState && temperatureCompensation !== "off"
          ? `Temperature correction: ${tempCompState.effectiveMode || "learning"} / ${Number(tempCompState.confidencePercent || 0)}% confidence / k=${Number(tempCompState.gainPerC || 0).toFixed(5)} / epoch ${Number(tempCompState.epoch || 0)}`
          : null;

        return `
          <article class="card">
            <div class="card-head">
              <div>
                <div class="name">${escapeHtml(card.plant || card.label || ("Probe " + card.sensor))}</div>
                <div class="meta">Probe ${escapeHtml(card.sensor ?? "-")}${reading.rssi ? " / " + escapeHtml(reading.rssi) + " dBm" : ""}${wateredNote ? " · " + escapeHtml(wateredNote) : ""}</div>
              </div>
              <div class="art">${artPreview(card.art || "sprout_pot")}<span>${escapeHtml(labelFor(artOptions, card.art || "sprout_pot"))}</span></div>
            </div>
            ${moistureMetric}
            ${tempCompNote ? `<div class="notice">${escapeHtml(tempCompNote)}</div>` : ""}
            ${trendNote ? '<div class="notice warn">Dry range has been trending lower - may be worth a manual check.</div>' : ""}
            ${metric("Battery", battPct == null ? "--%" : battPct + "%", battPct)}
          </article>
        `;
      }).join("");
    }

    function metric(name, value, percent, forceDanger, isMoisture = false, markRange = false) {
      const fill = forceDanger ? "danger" : (isMoisture ? moistureFillClass(percent) : batteryFillClass(percent));
      // Moisture's percent is signed/unclamped-below-zero (see pct()'s comment) - the bar
      // itself can't render negative width, so route it through barPercent() first. Battery
      // has no such extension, so its already-0-100 percent is used directly.
      const width = percent == null ? 0 : (isMoisture ? barPercent(percent) : percent);
      // The marker sits at a fixed visual position (MOISTURE_BAR_NEGATIVE_WIDTH_PCT of the
      // bar's width) - the same position barPercent(0) computes - not at MOISTURE_WATER_LINE_PCT
      // itself, which is now the alert-threshold VALUE (0), not a bar position.
      const waterLine = isMoisture ? `<div class="water-line" style="left:${MOISTURE_BAR_NEGATIVE_WIDTH_PCT}%"></div>` : "";
      const rangeLow = barPercent(MOISTURE_DANGER_PCT);
      const waterNowRange = markRange ? `<div class="water-now-range"><span style="left:${rangeLow}%;width:${barPercent(MOISTURE_WATER_LINE_PCT) - rangeLow}%"></span></div>` : "";
      return `
        <div class="metric">
          <div class="metric-row"><span>${name}</span><strong>${escapeHtml(value)}</strong></div>
          <div class="bar"><div class="fill ${fill}" style="width:${width}%"></div>${waterLine}</div>${waterNowRange}
        </div>
      `;
    }

    function renderDiagnostics() {
      if (!config) return;
      const seen = new Set();
      const rows = [];
      config.cards.forEach((card) => {
        if (card.sensor) {
          seen.add(Number(card.sensor));
          rows.push(diagnosticCard(card, readings[card.sensor] || {}));
        }
      });
      Object.values(readings).forEach((reading) => {
        if (!seen.has(Number(reading.sensor))) {
          rows.push(diagnosticCard({ sensor: reading.sensor, plant: "Unassigned" }, reading));
        }
      });
      $("diagnosticsList").innerHTML = rows.length ? rows.join("") : `<div class="notice">No probe readings yet.</div>`;
    }

    function diagnosticCard(card, reading) {
      const rssi = Number(reading.rssi);
      const quality = signalQuality(rssi);
      const received = Number(reading.received ?? 0);
      const missed = Number(reading.missedTotal ?? 0);
      const expected = received + missed;
      const loss = expected > 0 ? (missed * 100 / expected).toFixed(2) + "%" : "--";
      return `
        <article class="diag-card">
          <div class="diag-head">
            <div class="diag-title">${escapeHtml(card.plant || ("Probe " + card.sensor))}</div>
            <span class="pill ${quality.className}">${quality.label}</span>
          </div>
          <div class="diag-grid">
            ${diagCell("Probe", card.sensor || "--")}
            ${diagCell("RSSI", Number.isFinite(rssi) ? rssi + " dBm" : "--")}
            ${diagCell("Age", reading.ageMs == null ? "--" : formatAge(reading.ageMs))}
            ${reading.measurementAgeMs == null ? "" : diagCell("Measured", (reading.measurementAgeAtLeast ? "over " : "") + formatAge(reading.measurementAgeMs))}
            ${diagCell("Wake", reading.wake ?? "--")}
            ${diagCell("Received", reading.received ?? "--")}
            ${diagCell("Missed", reading.missedTotal ?? "--")}
            ${diagCell("Loss", loss)}
            ${diagCell("Battery", reading.batteryPercent == null ? "--" : reading.batteryPercent + "%")}
          </div>
        </article>
      `;
    }

    function diagCell(label, value) {
      return `<div class="diag-cell"><div class="diag-label">${label}</div><div class="diag-value">${escapeHtml(value)}</div></div>`;
    }

    function signalQuality(rssi) {
      if (!Number.isFinite(rssi)) return { label: "No Data", className: "" };
      if (rssi >= -75) return { label: "Strong", className: "good" };
      if (rssi >= -90) return { label: "Usable", className: "warn" };
      return { label: "Weak", className: "bad" };
    }

    function formatAge(ms) {
      const seconds = Math.max(0, Math.round(Number(ms) / 1000));
      if (seconds < 60) return seconds + "s";
      const minutes = Math.floor(seconds / 60);
      const rem = seconds % 60;
      return minutes + "m " + rem + "s";
    }

    function niceHistoryStep(rough) {
      const mag = Math.pow(10, Math.floor(Math.log10(rough)));
      const norm = rough / mag;
      const step = norm < 1.5 ? 1 : norm < 3 ? 2 : norm < 7 ? 5 : 10;
      return step * mag;
    }

    function formatHistoryValue(v, unit) {
      if (v == null) return "--";
      const rounded = Math.round(v * 10) / 10;
      return unit === "%" ? rounded.toFixed(0) + "%" : rounded.toLocaleString() + " " + unit;
    }

    const ONE_DAY_MS = 24 * 60 * 60 * 1000;

    // Time-only x-axis labels ("6:11 PM") are fine for the 6h/24h ranges but meaningless
    // once a range spans multiple days - the same time-of-day appears many times with no
    // way to tell which day it was. Add date context once the visible window is wide enough
    // that it matters, and drop to date-only once time-of-day precision isn't useful anymore.
    function formatHistoryTick(t, spanMs) {
      const date = new Date(t);
      if (spanMs > 10 * ONE_DAY_MS) {
        return date.toLocaleDateString([], { month: "numeric", day: "numeric" });
      }
      if (spanMs > 1.5 * ONE_DAY_MS) {
        return (
          date.toLocaleDateString([], { weekday: "short" }) +
          " " +
          date.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" })
        );
      }
      return date.toLocaleTimeString([], { hour: "numeric", minute: "2-digit" });
    }

    // Client-side, retroactive presentation smoothing (2026-08-23) ---------------------------
    // Ports the receiver firmware's FORMER robust centered moisture filter (smoothMoistureForDisplay(),
    // removed from the receiver 2026-12-11, which now shows readings as measured) and battery EMA
    // (calibrateRawBattery()) so the History chart recomputes "displayed" from the stored RAW
    // signal every time it renders, instead of only ever showing whatever the receiver's
    // filter baked in at ingest time. A parameter change therefore applies to the ENTIRE
    // already-stored history the moment it's changed - not just to new packets going forward -
    // with no refetch and no reflash. Defaults are the former firmware constants; the chart remains
    // a window-local simulation because history does not contain pre-window/reboot filter state.
    const SMOOTHING_DEFAULTS = {
      centerWindowPackets: 5,
      moistureAlpha: 0.125,
      noiseWateringMult: 4,
      wateringSpanPct: 12,
      maxStepSpanPct: 5,
      confirmPackets: 2,
      batteryAlpha: 0.2,
    };
    const SMOOTHING_STORAGE_KEY = "msv2.historySmoothingParams.v2";
    const SMOOTHING_FIELD_IDS = {
      centerWindowPackets: "smCenterWindowPackets",
      moistureAlpha: "smMoistureAlpha",
      noiseWateringMult: "smNoiseWateringMult",
      wateringSpanPct: "smWateringSpanPct",
      maxStepSpanPct: "smMaxStepSpanPct",
      confirmPackets: "smConfirmPackets",
      batteryAlpha: "smBatteryAlpha",
    };

    function loadSmoothingParams() {
      try {
        const stored = JSON.parse(localStorage.getItem(SMOOTHING_STORAGE_KEY) || "{}");
        return Object.assign({}, SMOOTHING_DEFAULTS, stored);
      } catch (err) {
        return Object.assign({}, SMOOTHING_DEFAULTS);
      }
    }

    function saveSmoothingParams(params) {
      try { localStorage.setItem(SMOOTHING_STORAGE_KEY, JSON.stringify(params)); } catch (err) { /* private-browsing etc - fine to skip persisting */ }
    }

    // Independent show/hide for the two series a raw-carrying chart draws (Moisture; the
    // experimental temperature-compensated FDC chart). Charts with only one series (Battery,
    // Board temperature, Raw FDC, Bare tank) ignore these - see the drawSmoothed/drawRaw use
    // in renderHistoryChart(), which only gates anything when the chart actually has a `.raw`.
    const CHART_VISIBILITY_STORAGE_KEY = "msv2.historyChartVisibility.v1";
    let showSmoothedSeries = true;
    let showRawSeries = true;
    try {
      const storedVisibility = JSON.parse(localStorage.getItem(CHART_VISIBILITY_STORAGE_KEY) || "{}");
      if (storedVisibility.showSmoothedSeries === false) showSmoothedSeries = false;
      if (storedVisibility.showRawSeries === false) showRawSeries = false;
    } catch (err) { /* private-browsing etc - fine to fall back to both visible */ }

    function saveChartVisibility() {
      try {
        localStorage.setItem(CHART_VISIBILITY_STORAGE_KEY, JSON.stringify({ showSmoothedSeries, showRawSeries }));
      } catch (err) { /* private-browsing etc - fine to skip persisting */ }
    }

    // Battery History defaults to the familiar derived percentage, but MSV3 rows retain the
    // probe's direct ADC millivolts too. Keep this independent from the raw/smoothed visibility
    // controls above: the mV view is one deliberately unsmoothed diagnostic line, not another
    // percentage overlay. Remember the choice so repeated charger checks open in the same unit.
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

    // Never let both go false - a hasRaw chart with neither series enabled has nothing to
    // plot. Toggling one back on when the other is already off is the reset path.
    function toggleChartSeries(which) {
      if (which === "smoothed") {
        showSmoothedSeries = !showSmoothedSeries;
        if (!showSmoothedSeries && !showRawSeries) showRawSeries = true;
      } else {
        showRawSeries = !showRawSeries;
        if (!showRawSeries && !showSmoothedSeries) showSmoothedSeries = true;
      }
      saveChartVisibility();
      writeChartVisibilityButtons();
      renderHistoryFromCache();
    }

    function writeChartVisibilityButtons() {
      const smoothedButton = $("toggleSmoothedButton");
      smoothedButton.textContent = showSmoothedSeries ? "Hide smoothed" : "Show smoothed";
      smoothedButton.classList.toggle("active", !showSmoothedSeries);
      const rawButton = $("toggleRawButton");
      rawButton.textContent = showRawSeries ? "Hide raw" : "Show raw";
      rawButton.classList.toggle("active", !showRawSeries);
    }

    function writeSmoothingFormValues(params) {
      for (const key of Object.keys(SMOOTHING_FIELD_IDS)) {
        $(SMOOTHING_FIELD_IDS[key]).value = params[key];
      }
    }

    function readSmoothingFormValues() {
      const bounds = {
        centerWindowPackets: [3, 31, true], moistureAlpha: [0.01, 1, false],
        noiseWateringMult: [0, 100, false],
        wateringSpanPct: [0, 100, false], maxStepSpanPct: [0.1, 100, false],
        confirmPackets: [1, 255, true], batteryAlpha: [0.01, 1, false],
      };
      const params = {};
      for (const key of Object.keys(SMOOTHING_FIELD_IDS)) {
        // An emptied field (Number("") === 0, which IS finite) must fall back to the
        // documented default, not silently become 0 and then get clamped to whatever
        // this field's minimum happens to be - that's not the same value and there's no
        // indication to the user that a blank box became the minimum instead of the default.
        const text = $(SMOOTHING_FIELD_IDS[key]).value.trim();
        const raw = text === "" ? Number.NaN : Number(text);
        const [minimum, maximum, integer] = bounds[key];
        let value = Number.isFinite(raw) ? raw : SMOOTHING_DEFAULTS[key];
        value = Math.min(maximum, Math.max(minimum, value));
        params[key] = integer ? Math.round(value) : value;
        if (key === "centerWindowPackets" && params[key] % 2 === 0) {
          params[key] += params[key] < maximum ? 1 : -1;
        }
      }
      return params;
    }

    function moisturePresentationSpan(measured, learnedSpan) {
      if (Number.isFinite(learnedSpan) && learnedSpan > 0) {
        return Math.min(65535, Math.floor(learnedSpan));
      }
      return Math.max(20, Math.floor(measured / 5));
    }

    function medianOfValues(values) {
      const sorted = values.slice().sort((a, b) => a - b);
      return sorted[Math.floor(sorted.length / 2)];
    }

    // Browser port of the receiver's former smoothMoistureForDisplay() (removed 2026-12-11).
    // The robust median center rejects isolated spikes before a symmetric low-pass tracks
    // it in both directions. The old drying ratchet accepted low excursions while ignoring
    // equal high excursions, which inevitably pulled a stationary signal below its centroid
    // and later misclassified the accumulated gap as watering.
    // MSV4 points (point.hold) also get the receiver's drying hold: the shown value does not
    // rise between waterings unless the tracker stays above it for HOLD_RELEASE_MS. The hold
    // sits on the tracker's OUTPUT and the watering test uses the tracker, which is what keeps
    // it from repeating the old ratchet's walk-down-then-false-watering cycle.
    const HOLD_RELEASE_MS = 36 * 60 * 60 * 1000;
    function smoothMoistureSeries(rawPoints, p) {
      const out = [];
      const centerWindow = [];
      const windowPackets = Math.max(3, Math.round(p.centerWindowPackets) | 1);
      let displayed = null, filteredQ8 = null, wateringStreak = 0, holdAboveSince = null;

      for (const point of rawPoints) {
        const measured = point.raw;
        if (measured == null) continue;

        centerWindow.push(measured);
        if (centerWindow.length > windowPackets) centerWindow.shift();

        if (displayed === null) {
          displayed = measured;
          filteredQ8 = measured * 256;
          holdAboveSince = null;
          out.push({ t: point.t, v: displayed, raw: measured });
          continue;
        }

        // Do not let a two-sample pseudo-center move the startup value. The first full
        // window is the earliest point with the promised two-outlier rejection.
        if (centerWindow.length < windowPackets) {
          out.push({ t: point.t, v: displayed, raw: measured });
          continue;
        }

        const center = medianOfValues(centerWindow);
        const robustNoise = Math.max(1, medianOfValues(centerWindow.map((value) => Math.abs(value - center))));
        const span = moisturePresentationSpan(center, p.learnedSpan);
        const hold = Boolean(point.hold);
        const tracked = hold ? Math.floor((filteredQ8 + 128) / 256) : displayed;
        let wateringThreshold = Math.max(4, Math.ceil((span * p.wateringSpanPct) / 100));
        wateringThreshold = Math.max(wateringThreshold, Math.floor(tracked / 50));
        wateringThreshold = Math.max(wateringThreshold, robustNoise * p.noiseWateringMult);

        const wateringRise = center > tracked && center - tracked >= wateringThreshold;

        if (wateringRise) {
          wateringStreak++;
          if (wateringStreak >= Math.max(1, p.confirmPackets)) {
            displayed = center;
            filteredQ8 = center * 256;
            wateringStreak = 0;
            holdAboveSince = null;
          }
        } else {
          wateringStreak = 0;
          const targetQ8 = center * 256;
          let stepQ8 = Math.trunc((targetQ8 - filteredQ8) * p.moistureAlpha);
          const maxStepQ8 = Math.max(1, Math.floor((span * p.maxStepSpanPct) / 100)) * 256;
          stepQ8 = Math.max(-maxStepQ8, Math.min(maxStepQ8, stepQ8));
          filteredQ8 += stepQ8;
          const next = Math.floor((filteredQ8 + 128) / 256);
          if (hold && next > displayed) {
            if (next <= displayed + robustNoise) {
              holdAboveSince = null;          // within noise of the hold: not a rise
            } else {
              if (holdAboveSince === null) holdAboveSince = point.t;
              if (point.t - holdAboveSince >= HOLD_RELEASE_MS) {
                holdAboveSince = null;        // a lasting rise: show it, then hold from there
                displayed = next;
              }
            }
          } else {
            if (hold) holdAboveSince = null;
            displayed = next;
          }
        }

        out.push({ t: point.t, v: displayed, raw: measured });
      }

      return out;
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
      // Firmware's version returns uint8_t - it rounds to a whole percent HERE, before
      // that value ever reaches the EMA in smoothBatterySeries(). Rounding only at final
      // display time instead would blend a continuous float trajectory the receiver never
      // actually computed.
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
    // bits 24-31 fit RMS residual in 1e-4 of drive, bits 32-47 Cd in 0.01 pF. Cp and Cd are each
    // 0 when the probe's firmware did not send them (Cp until application 262150, Cd from 262152).
    // Division, not bit operators: the word exceeds JavaScript's 32-bit signed range.
    function msv4Diagnostics(row) {
      if (!isMsv4Row(row) || row.bare_tank_fdc_counts == null) return null;
      const word = Number(row.bare_tank_fdc_counts);
      if (!Number.isInteger(word) || word < 0 || word > 0xFFFFFFFFFFFF) return null;
      const cpDeciPf = Math.floor(word / 65536) % 256;
      const cdCentiPf = Math.floor(word / 4294967296) % 65536;
      return {
        cmPf: (word % 65536) / 10,
        cpPf: cpDeciPf ? cpDeciPf / 10 : null,
        residualPercent: (Math.floor(word / 16777216) % 256) / 100,
        cdPf: cdCentiPf ? cdCentiPf / 100 : null,
      };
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

    // EXPERIMENTAL moisture reading (2026-10-10): the capacitance the soil couples to the blade,
    // Cm + Cd minus the same probe's Cd in air, in pF. Zero in air. Unlike the moisture number it
    // is not made from the soil's resistance, which follows temperature. Not yet tested against
    // a watering: MSV4/docs/MSV4_EXPERIMENTAL_MOISTURE_2026-10-10.md.
    // Cd is the node capacitance minus the Cp that boot runs on, so an air value belongs to one
    // boot of one probe, and every boot gets its own entry: a reading from a boot with no entry
    // gets no value. The same table is AIR_BASELINES in
    // MSV4/scripts/msv4_experimental_moisture.py; verify_msv4_history_decode.mjs compares them.
    const MSV4_AIR_BASELINES = [
      { sensor: 10, boot: "2026-10-08T21:47:10-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-08T22:07:55-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T11:52:48-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T13:03:43-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 10, boot: "2026-10-11T20:39:37-07:00", cdAirPf: 13.72, cpPf: 8.69, rsOhm: 1000 },
      { sensor: 11, boot: "2026-10-13T22:47:17-07:00", cdAirPf: 13.52, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-14T11:38:16-07:00", cdAirPf: 13.52, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-14T23:28:49-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-15T17:35:51-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      { sensor: 11, boot: "2026-10-15T20:16:38-07:00", cdAirPf: 13.74, cpPf: 8.74, rsOhm: 3300 },
      // Board 5 at the final R15 5.6 kohm, a 10-minute build (one wake per reading); Cp not read.
      { sensor: 14, boot: "2026-12-04T15:06:51-08:00", cdAirPf: 23.97, cpPf: null, rsOhm: 5600, wakePeriodMs: 600000 },
      // Boards 1-3, sealed, at 5.6 kohm on the 10-minute build: overnight in air on the desk, 2026-12-12/13.
      { sensor: 10, boot: "2026-12-12T22:20:04-08:00", cdAirPf: 15.20, cpPf: 8.99, rsOhm: 5600, wakePeriodMs: 600000 },
      { sensor: 11, boot: "2026-12-12T21:40:41-08:00", cdAirPf: 15.13, cpPf: 8.92, rsOhm: 5600, wakePeriodMs: 600000 },
      { sensor: 12, boot: "2026-12-12T22:04:31-08:00", cdAirPf: 15.22, cpPf: 8.86, rsOhm: 5600, wakePeriodMs: 600000 },
    ];
    // rsOhm is R15 for that boot: board 1's 1 kohm and board 2's 3.3 kohm periods; every board has
    // had 5.6 kohm since 2026-11-21 (the final configuration), MSV4_FITTED_RS_OHM below.
    // Which boot a reading belongs to comes from the reading: the probe counts one wake a minute
    // from 1 at boot, so its boot began (wake - 1) minutes earlier. An entry is that boot's when
    // it starts within two minutes of that, plus 0.2 % of the time since (the probe's clock is
    // an RC oscillator).
    const MSV4_WAKE_PERIOD_MS = 60000;
    const MSV4_BOOT_MATCH_MS = 120000;
    const MSV4_BOOT_MATCH_PER_UPTIME = 0.002;

    // The entry for the boot this row was taken on, or null.
    function msv4BootEntry(row, sensor) {
      const wake = Number(row?.wake);
      if (row == null || row.received_at == null || !Number.isInteger(wake) || wake < 1) return null;
      const receivedMs = new Date(row.received_at).getTime();
      let baseline = null;
      let nearestMs = Infinity;
      for (const entry of MSV4_AIR_BASELINES) {
        // A 10-minute build counts one wake per reading, so its boot lies further back.
        const uptimeMs = (wake - 1) * (entry.wakePeriodMs ?? MSV4_WAKE_PERIOD_MS);
        const slackMs = MSV4_BOOT_MATCH_MS + MSV4_BOOT_MATCH_PER_UPTIME * uptimeMs;
        const offMs = Math.abs(Date.parse(entry.boot) - (receivedMs - uptimeMs));
        if (entry.sensor === Number(sensor) && offMs <= slackMs && offMs < nearestMs) {
          baseline = entry;
          nearestMs = offMs;
        }
      }
      return baseline;
    }

    function msv4SoilCoupledPf(row, sensor) {
      const fitted = msv4Diagnostics(row);
      const baseline = msv4BootEntry(row, sensor);
      if (fitted == null || fitted.cdPf == null || baseline == null) return null;
      // An open reading has no Cm. Negative values are kept: below the air value is information.
      const cmPf = msv4IsOpen(row) ? 0 : fitted.cmPf;
      return Math.round((cmPf + fitted.cdPf - baseline.cdAirPf) * 100) / 100;
    }

    // The fit residual as a share of what the electrodes add to the sweep (2026-10-10). The
    // probe sends its residual as a share of the DRIVE; a wetter medium loads the node harder, so
    // the response being fitted is larger and the same proportional misfit is a larger number.
    // This divides by the size of that response: the rms, over the sweep's eight frequencies, of
    // the fitted transfer minus the transfer with the electrodes switched out (Cp alone).
    // Rs is the boot's R15 (the probe sketch's SPEC_RS, default MSV4_FITTED_RS_OHM); the clock and
    // divisors are its FE_CLOCK_HZ and SPEC_N; relative_residual_percent() in
    // MSV4/scripts/msv4_experimental_moisture.py is the same sum.
    const MSV4_FITTED_RS_OHM = 5600;
    const MSV4_SWEEP_CLOCK_HZ = 16000000;
    const MSV4_SWEEP_DIVISORS = [64, 48, 32, 24, 16, 12, 8, 6];
    // Of the drive: below this the electrodes add nothing to take a share of.
    const MSV4_SIGNAL_FLOOR = 0.001;

    function msv4RelativeResidualPercent(row, sensor) {
      const fitted = msv4Diagnostics(row);
      const baseline = msv4BootEntry(row, sensor);
      if (fitted == null || fitted.cdPf == null || baseline == null || baseline.cpPf == null) return null;
      const rsoil = msv4IsOpen(row) ? null : msv4RsoilOhm(row);
      const rs = baseline.rsOhm ?? MSV4_FITTED_RS_OHM;
      const cpF = baseline.cpPf * 1e-12;
      let total = 0;
      for (const divisor of MSV4_SWEEP_DIVISORS) {
        const w = 2 * Math.PI * MSV4_SWEEP_CLOCK_HZ / divisor;
        let g = 0;
        let b = w * (fitted.cdPf * 1e-12 + cpF);
        if (rsoil != null && fitted.cmPf > 0) {
          const x = 1 / (w * fitted.cmPf * 1e-12);   // the branch is rsoil - jx
          g = rsoil / (rsoil * rsoil + x * x);
          b += x / (rsoil * rsoil + x * x);
        }
        // H = 1 / (dr + j di), with the electrodes; 1 / (1 + j d0) without.
        const dr = 1 + rs * g;
        const di = rs * b;
        const d0 = rs * w * cpF;
        const m = dr * dr + di * di;
        const m0 = 1 + d0 * d0;
        const re = dr / m - 1 / m0;
        const im = -di / m + d0 / m0;
        total += re * re + im * im;
      }
      const signal = Math.sqrt(total / MSV4_SWEEP_DIVISORS.length);
      return signal > MSV4_SIGNAL_FLOOR ? Math.round(fitted.residualPercent / signal * 100) / 100 : null;
    }

    // Faithful port of calibrateRawBattery() in Treebeard_ESP32_Display_Runtime.ino. Rows that predate raw-battery history (before
    // migration 032) or come from a probe still on the legacy no-raw packet format have no
    // rawBatteryMv/rawCharging - those pass straight through as whatever the receiver's own
    // ingest-time filter already computed, with no raw overlay possible, and reset the filter
    // state so the next raw-carrying row cold-starts instead of blending across the gap.
    function smoothBatterySeries(rows, p) {
      const out = [];
      let smoothed = null;

      for (const row of rows) {
        if (row.rawBatteryMv == null || row.rawCharging == null) {
          if (row.batteryPercent != null) {
            out.push({ t: row.t, v: row.batteryPercent });
          }
          smoothed = null;
          continue;
        }

        const rawPct = row.msv4 ? msv4BatteryMvToPercent(row.rawBatteryMv)
          : row.msv3Ceiling ? msv3BatteryMvToPercent(row.rawBatteryMv)
          : batteryMvToPercent(row.rawBatteryMv);
        if (smoothed === null) {
          smoothed = rawPct;
        } else {
          smoothed += p.batteryAlpha * (rawPct - smoothed);
        }

        out.push({
          t: row.t,
          v: Math.round(smoothed),
          raw: rawPct,
        });
      }

      return out;
    }

    // Exact stored ADC values for charger/harvester diagnostics. Deliberately no EMA and no
    // voltage-to-percent conversion: each point must remain the millivolts the probe reported.
    function rawBatteryMillivoltSeries(rows) {
      return rows.flatMap((row) => {
        const mv = Number(row.rawBatteryMv);
        return row.rawBatteryMv != null && Number.isInteger(mv) && mv >= 0 && mv <= 0xffff
          ? [{ t: row.t, v: mv }]
          : [];
      });
    }

    // Rows from the most recent loadHistory() fetch, cached so a Smoothing-panel parameter
    // change can recompute both charts instantly with no refetch.
    let lastHistoryRows = [];
    // The probe those rows belong to. The selector can already show another one while its rows
    // are still loading, and the experimental MSV4 reading needs the probe's own air value.
    let lastHistorySensor = null;
    // 2026-12-24 (maintainer: "the x axis does not line up on all the plots"): the one time axis every History chart
    // draws on, so the same moment sits at the same place on all of them. loadHistoryInner() sets it with the rows.
    // Never give a chart its own range: before this, two charts used the selected range and the rest their own data.
    let historyTimeRange = null;
    let dryingCache = null;

    // 2026-12-17 (maintainer: "which one of these signals is actually used for water now? ... where the water now
    // threshold is gonna get hit on the y axis"): the card's water-now line, percent of the cycle's fastest drying
    // speed, as the receiver's /ui saves it (blank = 25). Sent to the cloud so its WATER NOW matches the card.
    function waterLineFor(sensor) {
      const card = (config?.cards || []).find(c => Number(c.sensor) === Number(sensor));
      const line = Number(card?.moisture?.waterLine);
      return Number.isFinite(line) && line > 0 ? Math.round(Math.max(5, Math.min(60, line))) : 25;
    }

    function localWaterLine() {
      const line = Number(readings[$("historySensorSelect").value]?.autoCal?.waterLeftLine);
      return line >= 5 && line <= 60 ? line : null;
    }

    function waterNowState(p) {
      if (localWaterLine() != null) return "Drying speed is informational";
      if (p.state === "water now") return "WATER NOW";
      if (p.state === "overdue") return "OVERDUE";
      if (p.ratio == null) return "Learning how fast the soil dries";
      const slow = p.ratio <= (p.line ?? waterLineFor(lastHistorySensor) / 100);
      const dry = p.left == null || p.left <= 25;
      if (slow && dry) return "Drying slowly with little water left";
      if (slow) return "Drying slowly, with more than 25% water left";
      return "still drying";
    }

    const WATER_LEFT_STEP_TEXT = {
      wetter: "wetter soil (a watering)",
      depth: "blade depth changed (taken out)",
      contact: "blade contact disturbed (taken out)",
    };

    function renderWaterLeftHistory(series, isMsv4, from, until, markers) {
      $("historyWaterLeftSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until);
      const line = localWaterLine();
      $("historyReminderHelp").textContent = line == null
        ? "Your plant card shows the current reminder. A watering timer uses days since watering."
        : "The receiver reminds you at " + line + "% water left or less. The reminder stays on until watering. The history estimate can differ slightly because it uses uploaded readings.";
      const detail = (p) => (p.steps || []).map(k => "step: " + (WATER_LEFT_STEP_TEXT[k] || k)).join(" · ");
      renderHistoryChart("historyWaterLeftChart", "historyWaterLeftTooltip", "historyWaterLeftLatest", points, "#257de0", "%", {
        maxGapMs: 3600000, detail, markers, unclamped: true, dayTicks: true,
        refLines: [{ v: line ?? 25, label: line == null ? "Low water 25%" : "Reminder " + line + "%" }],
        emptyText: series == null ? "Water-left history unavailable." : "No estimate yet. A new probe needs at least 12 hours in soil.",
      });
    }

    // 2026-12-17: the line is the WATER NOW rule's own number (slope.ts slopeHourly ratio; since 2026-12-23 the fall
    // between two 24 h medians of soil C over the fastest such fall this cycle), with the card's line drawn on it.
    // Before this the line was a separate 1-day drop in pF/day that the alert never used.
    function renderDryingHistory(series, isMsv4, from, until, markers) {
      $("historyDryingSection").classList.toggle("hidden", !isMsv4);
      if (!isMsv4) return;
      const points = (series || []).filter(p => p.t >= from && p.t <= until && p.ratio != null)
        .map(p => ({ ...p, v: 100 * p.ratio, alertStart: localWaterLine() == null && !!p.waterNowStart }));
      const line = points.length && points[points.length - 1].line != null ? points[points.length - 1].line
        : waterLineFor(lastHistorySensor) / 100;
      const detail = (p) => [
        p.left == null ? null : "water left " + Math.round(p.left) + " %",
        waterNowState(p),
      ].filter(Boolean).join(" · ");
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
      const settleEnd = settlingNow ? new Date(lastMark.t + settleMs).toLocaleString([], {
        weekday: "short", hour: "numeric", minute: "2-digit" }) : "";
      renderHistoryChart("historyDryingChart", "historyDryingTooltip", "historyDryingLatest", points, "#a78bfa", "%", {
        maxGapMs: 3600000, detail, markers, unclamped: true, bands,
        refLines: localWaterLine() != null ? [] : [{ v: 100 * line, label: "Slow drying · " + Math.round(100 * line) + "%" }],
        emptyText: series == null ? "Drying-speed history unavailable."
          : settlingNow ? "Learning how fast the soil dries."
          : "No speed recorded here. The first takes about 2 days after a watering.",
      });
      $("historyDryingSignal").textContent = settlingNow
        ? "Drying speed expected " + settleEnd + "."
        : points.length ? detail(points[points.length - 1]) +
          (points.some(p => p.alertStart) ? " · Orange dots: WATER NOW started." : "") : "";
    }

    // FDC2214 DATA is proportional to 1/sqrt(L*C)/fref. Connected and bare readings in one
    // packet use the same FDC, reference clock, inductor and close-in-time thermal state, so
    // (Dbare/Dconnected)^2 estimates Cconnected/Cbare. Subtracting one reports the connected
    // electrode/soil contribution relative to the bare tank. Keeping this dimensionless avoids
    // a window-dependent baseline and preserves the exact sign: larger means more capacitance
    // and therefore wetter. This is reference normalization, not calibrated soil-water percent.
    function msv3ReferenceExcessPercent(row) {
      if (!row) return null;
      // An MSV4 row (moisture_scale 4) holds a resistance and a packed diagnostics word in these
      // two columns. Written out rather than calling isMsv4Row(): this function is evaluated on
      // its own by verify_msv3_reference_compensation.mjs and must not need the rest of the page.
      if (Number(row.moisture_scale) === 4) return null;
      const connected = Number(row.raw_fdc_counts);
      const bare = Number(row.bare_tank_fdc_counts);
      const maxFdcCount = 0x0FFFFFFF;
      if (!Number.isInteger(connected) || connected <= 0 || connected > maxFdcCount) return null;
      if (!Number.isInteger(bare) || bare <= 0 || bare > maxFdcCount) return null;
      const ratio = bare / connected;
      const excessPercent = (ratio * ratio - 1) * 100;
      return Number.isFinite(excessPercent) ? excessPercent : null;
    }

    function msv3TemperatureCompensatedExcessPercent(row) {
      if (!row || row.temperature_compensated_log_ratio_ppm == null) return null;
      const ppm = Number(row.temperature_compensated_log_ratio_ppm);
      if (!Number.isInteger(ppm) || ppm < 0 || ppm > 655340) return null;
      const excessPercent = Math.expm1(ppm / 1000000) * 100;
      return Number.isFinite(excessPercent) ? excessPercent : null;
    }

    const TEMPERATURE_COMPENSATION_TREND_TIME_CONSTANT_MS = 12 * 60 * 60 * 1000;
    const TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION = 0.03;
    const TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION = 0.0035;

    // The probe's wake counter is 3 bytes on the wire (see the sketch's advertising layout), so
    // it wraps at 2^24. At the ~70 s advertise cadence that is roughly 37 years away, but the
    // wrap still has to be distinguished from a restart or the chart would split once, wrongly,
    // at a moment nobody would ever debug.
    const WAKE_COUNTER_MODULUS = 16777216;

    // Are these two history rows CONSECUTIVE probe wakes?
    //
    // This question is the whole fix. The receiver detects an epoch boundary by comparing each
    // observation against the one immediately before it, using per-sample thresholds (3% of the
    // connected count, 0.35% of the bare reference). The client used to apply those same
    // per-sample thresholds to whatever rows it happened to be holding -- and for any range long
    // enough to engage server-side sampling, those rows are K observations apart.
    //
    // Measured with an oracle running both algorithms over the same 600-wake trace, with an
    // ordinary gradual watering at 0.8% per wake (below this repo's own measured per-watering
    // step, and far below the 3% threshold, so the receiver correctly saw ONE epoch):
    //     sampleEvery=1  -> client agreed, 600 of 600 points plotted
    //     sampleEvery=5  -> false split, 1 of 120 points plotted
    //     sampleEvery=10 -> false split, 1 of 60 points plotted
    // Because the loop below keeps only the LAST boundary and slices from it, a single spurious
    // step anywhere near the end of the window collapses the entire chart to a handful of points.
    // That is a real, intermittent, range-dependent disappearance of the compensated chart.
    //
    // Gating on sampleEvery === 1 would not be enough: an unsampled window can still be missing
    // rows (an upload gap, a dropped advertisement, a row whose compensated value was invalid).
    // Adjacency has to be PROVEN, and `wake` proves it -- the same counter the receiver itself
    // uses. Modular arithmetic so a wrap reads as adjacent rather than as a 16-million-wake gap.
    function consecutiveWakes(previous, current) {
      const a = Number(previous?.wake);
      const b = Number(current?.wake);
      if (!Number.isFinite(a) || !Number.isFinite(b)) return false;
      return ((b - a) % WAKE_COUNTER_MODULUS + WAKE_COUNTER_MODULUS) % WAKE_COUNTER_MODULUS === 1;
    }

    // The receiver resets its compensation epoch on `wake < previous.wake` -- a probe restart,
    // which re-seeds gainPerC, referenceTempC and the slow moisture baseline from defaults. That
    // happens on every OTA, every watchdog reset, and every boot-guard DFU escape, and the client
    // never used to notice: the counts either side of a restart are nearly identical (same soil,
    // same electrode), so both step tests pass and two different models were charted as one epoch.
    // Mirrors the receiver EXACTLY -- `wake < previous.wake`, with no special case for the 2^24
    // counter wrap. The receiver has no wrap exclusion either, so at a wrap it does reset the
    // compensation epoch; excluding the wrap here to be "more correct" would make the chart
    // disagree with the model that actually produced the numbers. Equivalence with the receiver
    // is the property worth having, and a spurious epoch reset ~37 years in is harmless anyway.
    function probeRestarted(previous, current) {
      const a = Number(previous?.wake);
      const b = Number(current?.wake);
      if (!Number.isFinite(a) || !Number.isFinite(b)) return false;
      return b < a;
    }

    function latestTemperatureCompensationEpochRows(rows) {
      const candidates = rows.filter((row) =>
        msv3TemperatureCompensatedExcessPercent(row) != null);
      let epochStart = 0;
      for (let index = 1; index < candidates.length; index++) {
        const previous = candidates[index - 1];
        const current = candidates[index];
        const versionChanged = Number(previous.temperature_compensation_model_version) !==
          Number(current.temperature_compensation_model_version);

        // Only meaningful between consecutive wakes; see consecutiveWakes() above.
        let steppedApart = false;
        if (consecutiveWakes(previous, current)) {
          const connectedStep = Number(previous.raw_fdc_counts) > 0 && Number(current.raw_fdc_counts) > 0
            ? Math.abs(Number(current.raw_fdc_counts) / Number(previous.raw_fdc_counts) - 1)
            : 0;
          const bareStep = Number(previous.bare_tank_fdc_counts) > 0 && Number(current.bare_tank_fdc_counts) > 0
            ? Math.abs(Number(current.bare_tank_fdc_counts) / Number(previous.bare_tank_fdc_counts) - 1)
            : 0;
          steppedApart =
            connectedStep > TEMPERATURE_COMPENSATION_MAX_CONNECTED_STEP_FRACTION ||
            bareStep > TEMPERATURE_COMPENSATION_MAX_BARE_STEP_FRACTION;
        }

        if (versionChanged || steppedApart || probeRestarted(previous, current)) {
          epochStart = index;
        }
      }
      return candidates.slice(epochStart);
    }

    // A time-aware exponential moving average has no hard window boundary, so an old thermal
    // cluster can never fall out all at once and make the displayed trend jump. Using elapsed
    // time rather than a fixed per-packet alpha also keeps the response identical when history
    // is sampled down or an occasional advertisement is missing.
    function addExponentialMovingAverageTrend(points, timeConstantMs) {
      let previousTime = null;
      let trend = null;
      return points.map((point) => {
        if (trend == null || previousTime == null) {
          trend = point.v;
        } else {
          const elapsedMs = Math.max(0, point.t - previousTime);
          const alpha = timeConstantMs > 0 ? 1 - Math.exp(-elapsedMs / timeConstantMs) : 1;
          trend += alpha * (point.v - trend);
        }
        previousTime = point.t;
        return { ...point, trend };
      });
    }

    // 2026-12-15: the History groups (Metrics / Raw signals / Device). A group with no visible chart for this probe
    // is hidden; each group's open/closed state is remembered in this browser.
    const HISTORY_GROUPS = ["historyGroupMetrics", "historyGroupRaw", "historyGroupDevice"];
    function updateHistoryGroups() {
      for (const id of HISTORY_GROUPS) {
        const group = $(id);
        if (!group) continue;
        const shown = [...group.querySelectorAll(":scope > section.chart-card")].some((sec) => !sec.classList.contains("hidden"));
        group.classList.toggle("hidden", !shown);
      }
    }
    for (const id of HISTORY_GROUPS) {
      const group = $(id);
      if (!group) continue;
      const saved = localStorage.getItem("historyGroupOpen:" + id);
      if (saved !== null) group.open = saved === "1";
      group.addEventListener("toggle", () => localStorage.setItem("historyGroupOpen:" + id, group.open ? "1" : "0"));
    }
    // Every chart shows or hides itself by its "hidden" class, from many places; watch for that instead of calling
    // updateHistoryGroups() from each. A toggle that changes nothing writes no attribute, so this cannot loop.
    new MutationObserver(updateHistoryGroups).observe($("historyView"), { subtree: true, attributes: true, attributeFilter: ["class"] });
    updateHistoryGroups();

    function renderHistoryFromCache() {
      // Deliberately does NOT call writeSmoothingFormValues() here - this runs on every
      // "input" event (every keystroke), and writing the clamped value back into the field
      // mid-edit fights the user typing a decimal (e.g. "0.5": the "0." keystroke parses as
      // 0, clamps, and would get rewritten to "0.01" before "5" can ever be typed). The
      // field snaps to its clamped, canonical value on blur instead - see the "change"
      // listener below.
      const params = readSmoothingFormValues();
      saveSmoothingParams(params);

      const selectedReading = readings[$("historySensorSelect").value] || {};
      const learned = selectedReading.autoCal;
      const learnedSpan = learned && learned.ready && Number(learned.wetBound) > Number(learned.dryBound)
        ? Number(learned.wetBound) - Number(learned.dryBound)
        : null;
      const moistureParams = Object.assign({}, params, { learnedSpan });

      const moistureRaw = lastHistoryRows
        .map((r) => ({ t: new Date(r.received_at).getTime(), raw: r.moisture, hold: isMsv4Row(r) }))
        .filter((point) => point.raw != null);
      const moisturePoints = smoothMoistureSeries(moistureRaw, moistureParams);

      const batteryRows = lastHistoryRows.map((r) => ({
        t: new Date(r.received_at).getTime(),
        rawBatteryMv: r.raw_battery_mv,
        rawCharging: r.raw_charging,
        batteryPercent: r.battery_percent,
        msv4: isMsv4Row(r),
        msv3Ceiling: (Number(r.moisture_scale) === 2 || Number(r.moisture_scale) === 3) &&
          Number($("historySensorSelect").value) !== MSV3_UNREWORKED_SENSOR_ID,
      }));
      const batteryPercentPoints = smoothBatterySeries(batteryRows, params);
      const batteryMillivoltPoints = rawBatteryMillivoltSeries(batteryRows);
      const effectiveBatteryUnit = writeBatteryHistoryUnitButtons(batteryMillivoltPoints.length > 0);
      const batteryPoints = effectiveBatteryUnit === "mv" ? batteryMillivoltPoints : batteryPercentPoints;

      renderHistoryChart("historyMoistureChart", "historyMoistureTooltip", "historyMoistureLatest", moisturePoints, "#3987e5", "");
      renderHistoryChart(
        "historyBatteryChart",
        "historyBatteryTooltip",
        "historyBatteryLatest",
        batteryPoints,
        "#199e70",
        effectiveBatteryUnit === "mv" ? "mV" : "%",
      );

      // board_temp_quarter_c is nullable (MSV3-only, quarter-degree C) - only show the card
      // once the selected probe actually has at least one reading, so every MSV2 probe and
      // any MSV3 probe still on pre-diagnostics firmware doesn't get a permanent empty chart.
      const tempPoints = lastHistoryRows
        .filter((r) => r.board_temp_quarter_c != null)
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.board_temp_quarter_c / 4 }));
      $("historyTempSection").classList.toggle("hidden", tempPoints.length === 0);
      // The same column is the nRF die on MSV3 and the blade-tip NTC on MSV4.
      const historyIsMsv4 = lastHistoryRows.some(isMsv4Row);
      $("historyTempTitle").textContent = historyIsMsv4
        ? "Blade-tip thermistor temperature (in the soil)"
        : "Board (die) temperature";
      if (tempPoints.length) {
        renderHistoryChart("historyTempChart", "historyTempTooltip", "historyTempLatest", tempPoints, "#e5723f", "°C");
      }

      const rawFdcPoints = lastHistoryRows
        .filter((r) => r.raw_fdc_counts != null && !isMsv4Row(r))
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.raw_fdc_counts }));
      $("historyRawFdcSection").classList.toggle("hidden", rawFdcPoints.length === 0);
      if (rawFdcPoints.length) {
        renderHistoryChart("historyRawFdcChart", "historyRawFdcTooltip", "historyRawFdcLatest", rawFdcPoints, "#9b6bd6", "");
      }

      // One card per MSV4 quantity, each built from whole rows so nothing is paired across rows.
      const historySeries = (valueOf) => lastHistoryRows
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: valueOf(r) }))
        .filter((point) => point.v != null && Number.isFinite(point.v));
      const renderOptionalHistoryCard = (name, points, color, unit) => {
        $(`history${name}Section`).classList.toggle("hidden", points.length === 0);
        if (points.length) {
          renderHistoryChart(`history${name}Chart`, `history${name}Tooltip`, `history${name}Latest`, points, color, unit);
        }
      };
      renderOptionalHistoryCard(
        "Msv4Coupled", historySeries((r) => msv4SoilCoupledPf(r, lastHistorySensor)), "#d95926", "pF");
      renderOptionalHistoryCard("Msv4DieTemp", historySeries(msv4DieTempC), "#e0a23f", "°C");
      renderOptionalHistoryCard("Msv4Cd", historySeries((r) => msv4Diagnostics(r)?.cdPf), "#5fb878", "pF");
      // Resistance and Cm exist only while something conducts. An open reading keeps the card on
      // screen and says so, instead of drawing the ceiling as if it had been measured.
      const msv4Rows = lastHistoryRows.filter(isMsv4Row);
      const latestMsv4Row = msv4Rows[msv4Rows.length - 1];
      const rsoilPoints = historySeries((r) => (msv4IsOpen(r) ? null : msv4RsoilOhm(r)));
      $("historyMsv4RsoilSection").classList.toggle("hidden", msv4Rows.length === 0);
      if (msv4Rows.length) {
        renderHistoryChart(
          "historyMsv4RsoilChart", "historyMsv4RsoilTooltip", "historyMsv4RsoilLatest", rsoilPoints, "#9b6bd6", "Ω",
          { emptyText: "Open circuit for this whole period: there is no resistance to plot." });
        if (msv4IsOpen(latestMsv4Row)) {
          $("historyMsv4RsoilLatest").textContent =
            `latest: OPEN, nothing conducting (blade in air or not touching soil) · ${new Date(latestMsv4Row.received_at).toLocaleString()}`;
        }
      }
      renderOptionalHistoryCard("Msv4Rsoil25", historySeries(msv4Rsoil25Ohm), "#3987e5", "Ω at 25 °C");
      renderOptionalHistoryCard(
        "Msv4Cm", historySeries((r) => (msv4IsOpen(r) ? null : msv4Diagnostics(r)?.cmPf)), "#3fb8c9", "pF");
      renderOptionalHistoryCard(
        "Msv4RelativeResidual", historySeries((r) => msv4RelativeResidualPercent(r, lastHistorySensor)),
        "#d5a63c", "% of signal");
      renderOptionalHistoryCard("Msv4Cp", historySeries((r) => msv4Diagnostics(r)?.cpPf), "#8a94a6", "pF");
      renderOptionalHistoryCard(
        "Rssi", historySeries((r) => (r.rssi == null ? null : Number(r.rssi))), "#c77dba", "dBm");

      const bareTankPoints = lastHistoryRows
        .filter((r) => r.bare_tank_fdc_counts != null && !isMsv4Row(r))
        .map((r) => ({ t: new Date(r.received_at).getTime(), v: r.bare_tank_fdc_counts }));
      $("historyBareTankSection").classList.toggle("hidden", bareTankPoints.length === 0);
      if (bareTankPoints.length) {
        renderHistoryChart("historyBareTankChart", "historyBareTankTooltip", "historyBareTankLatest", bareTankPoints, "#3fb8c9", "");
      }

      // Compute before any chart smoothing/downsampling from the two fields in each retained
      // history row. The server's sampled-history path keeps whole rows, so pairing survives.
      const fdcReferencePoints = lastHistoryRows
        .map((r) => ({
          t: new Date(r.received_at).getTime(),
          v: msv3ReferenceExcessPercent(r),
        }))
        .filter((point) => point.v != null);
      $("historyFdcReferenceSection").classList.toggle("hidden", fdcReferencePoints.length === 0);
      if (fdcReferencePoints.length) {
        renderHistoryChart(
          "historyFdcReferenceChart",
          "historyFdcReferenceTooltip",
          "historyFdcReferenceLatest",
          fdcReferencePoints,
          "#d5a63c",
          "% capacitance above bare",
        );
      }

      // Never draw one trend through an immersion/reinsertion, receiver model upgrade, or
      // other physical/configuration step. The solid 12-hour EWMA is the slow moisture trend;
      // corrected samples and raw bare-normalized samples share its axis so the actual
      // reduction can be judged without independent chart auto-scaling.
      const temperatureCompensatedRows = latestTemperatureCompensationEpochRows(lastHistoryRows);
      const temperatureCompensatedPoints = addExponentialMovingAverageTrend(temperatureCompensatedRows
        .map((r) => ({
          t: new Date(r.received_at).getTime(),
          v: msv3TemperatureCompensatedExcessPercent(r),
          raw: msv3ReferenceExcessPercent(r),
        }))
        .filter((point) => point.v != null), TEMPERATURE_COMPENSATION_TREND_TIME_CONSTANT_MS);
      $("historyTemperatureCompensatedSection").classList.toggle(
        "hidden", temperatureCompensatedPoints.length === 0);
      if (temperatureCompensatedPoints.length) {
        const versions = new Set(temperatureCompensatedRows
          .map((r) => Number(r.temperature_compensation_model_version))
          .filter(Number.isInteger));
        renderHistoryChart(
          "historyTemperatureCompensatedChart",
          "historyTemperatureCompensatedTooltip",
          "historyTemperatureCompensatedLatest",
          temperatureCompensatedPoints,
          "#20c997",
          `% capacitance above bare${versions.size === 1 ? ` (model v${[...versions][0]})` : ""}`,
          {
            primaryLabel: "corrected sample",
            rawLabel: "bare-normalized",
            trendLabel: "12 h EWMA moisture trend",
          },
        );
      }
    }

    function renderHistoryChart(svgId, tooltipId, latestId, points, color, unit, chartOptions = {}) {
      const svg = $(svgId);
      const tooltip = $(tooltipId);
      const latestEl = $(latestId);
      svg.innerHTML = "";

      if (!points.length) {
        svg.setAttribute("viewBox", "0 0 800 60");
        const t = document.createElementNS("http://www.w3.org/2000/svg", "text");
        t.setAttribute("x", 12);
        t.setAttribute("y", 32);
        t.setAttribute("class", "chart-axis");
        t.textContent = chartOptions.emptyText || "No data yet.";
        svg.appendChild(t);
        latestEl.textContent = "";
        return;
      }

      // dayTicks adds a row under the plot for the days-since-watering ticks (see below).
      const dayRow = chartOptions.dayTicks ? 18 : 0;
      const width = 800, height = 200 + dayRow, padL = 44, padR = 10, padT = 10, padB = 26 + dayRow;
      const plotW = width - padL - padR, plotH = height - padT - padB;
      const tMin = historyTimeRange?.from ?? points[0].t;
      const tMax = historyTimeRange?.until ?? points[points.length - 1].t;
      const tSpan = Math.max(1, tMax - tMin);

      // Diagnostic raw overlay (2026-08-23): points optionally carry `.raw`, the unsmoothed
      // measured value alongside the displayed one - same timestamps, built from the same
      // rows, so it always lines up point-for-point with the primary series with no separate
      // lookup needed. Undefined/null on every point (e.g. the battery chart) is a no-op.
      const hasRaw = points.some((p) => p.raw != null);
      const hasTrend = points.some((p) => p.trend != null);
      // The "Hide smoothed"/"Hide raw" buttons only mean something where a chart actually
      // draws both series - a single-line chart (Battery, Board temperature, ...) always
      // shows its one line regardless of either toggle.
      const drawSmoothed = !hasRaw || showSmoothedSeries;
      const drawRaw = hasRaw && showRawSeries;
      const allValues = points
        .flatMap((p) => [drawSmoothed ? p.v : null, drawRaw ? p.raw : null, hasTrend ? p.trend : null])
        .filter((v) => v != null);
      const refLines = chartOptions.refLines || [];
      let vMin = Math.min(...allValues, ...refLines.map(r => r.v));
      let vMax = Math.max(...allValues, ...refLines.map(r => r.v));
      if (vMin === vMax) { vMin -= 1; vMax += 1; }
      const pad = (vMax - vMin) * 0.1;
      vMin -= pad;
      vMax += pad;
      if (unit === "%" && !chartOptions.unclamped) { vMin = Math.max(0, vMin); vMax = Math.min(100, Math.max(vMax, vMin + 1)); }

      const x = (t) => padL + ((t - tMin) / tSpan) * plotW;
      const y = (v) => padT + (1 - (v - vMin) / (vMax - vMin)) * plotH;

      svg.setAttribute("viewBox", `0 0 ${width} ${height}`);
      const ns = "http://www.w3.org/2000/svg";

      const yStep = niceHistoryStep((vMax - vMin) / 4);
      for (let v = Math.ceil(vMin / yStep) * yStep; v <= vMax; v += yStep) {
        const gy = y(v);
        const line = document.createElementNS(ns, "line");
        line.setAttribute("x1", padL);
        line.setAttribute("x2", width - padR);
        line.setAttribute("y1", gy);
        line.setAttribute("y2", gy);
        line.setAttribute("class", "chart-grid");
        svg.appendChild(line);

        const label = document.createElementNS(ns, "text");
        label.setAttribute("x", padL - 6);
        label.setAttribute("y", gy + 3);
        label.setAttribute("text-anchor", "end");
        label.setAttribute("class", "chart-axis");
        // Whole numbers when the grid step is 1 or more; otherwise as many decimals as the step
        // needs, so a chart spanning less than a few units (temperature, pF, a residual) does not
        // label every grid line with the same rounded number.
        const yDecimals = yStep >= 1 ? 0 : Math.min(4, Math.ceil(-Math.log10(yStep) - 1e-9));
        label.textContent = yDecimals ? v.toFixed(yDecimals) : Math.round(v).toLocaleString();
        svg.appendChild(label);
      }

      // 2026-12-17: horizontal threshold lines (the WATER NOW line), labelled at the right edge.
      for (const r of refLines) {
        const ry = y(r.v);
        const ref = document.createElementNS(ns, "line");
        ref.setAttribute("x1", padL);
        ref.setAttribute("x2", width - padR);
        ref.setAttribute("y1", ry);
        ref.setAttribute("y2", ry);
        ref.setAttribute("stroke", "#ffad39");
        ref.setAttribute("stroke-width", "1.5");
        ref.setAttribute("stroke-dasharray", "6,4");
        svg.appendChild(ref);
        const refLabel = document.createElementNS(ns, "text");
        refLabel.setAttribute("x", width - padR - 4);
        refLabel.setAttribute("y", ry - 5);
        refLabel.setAttribute("text-anchor", "end");
        refLabel.setAttribute("class", "chart-axis");
        refLabel.style.fill = "#ffad39";
        refLabel.textContent = r.label;
        svg.appendChild(refLabel);
      }

      const tickCount = 4;
      for (let i = 0; i < tickCount; i++) {
        const t = tMin + (tSpan * i) / (tickCount - 1);
        const gx = x(t);
        const label = document.createElementNS(ns, "text");
        label.setAttribute("x", gx);
        label.setAttribute("y", height - 6);
        label.setAttribute("text-anchor", i === 0 ? "start" : i === tickCount - 1 ? "end" : "middle");
        label.setAttribute("class", "chart-axis");
        label.textContent = formatHistoryTick(t, tSpan);
        svg.appendChild(label);
      }

      // 2026-12-17 (maintainer: "needs some type of info in the history saying (settling period) ... to explain the
      // break in the plot"): shaded spans with a label under the cycle-mark labels, drawn under the data.
      for (const b of chartOptions.bands || []) {
        const b0 = Math.max(b.from, tMin), b1 = Math.min(b.to, tMax);
        if (b1 <= b0) continue;
        const band = document.createElementNS(ns, "rect");
        band.setAttribute("x", x(b0));
        band.setAttribute("y", padT);
        band.setAttribute("width", Math.max(1, x(b1) - x(b0)));
        band.setAttribute("height", plotH);
        band.setAttribute("fill", "#9aa4b2");
        band.setAttribute("fill-opacity", "0.12");
        svg.appendChild(band);
        if (x(b1) - x(b0) >= 70) {
          const bandLabel = document.createElementNS(ns, "text");
          bandLabel.setAttribute("x", (x(b0) + x(b1)) / 2);
          bandLabel.setAttribute("y", padT + 26);
          bandLabel.setAttribute("text-anchor", "middle");
          bandLabel.setAttribute("class", "chart-axis");
          bandLabel.style.fill = "#9aa4b2";
          bandLabel.textContent = b.label;
          svg.appendChild(bandLabel);
        }
      }

      // 2026-12-15: vertical cycle marks from the cloud (plant-dashboard cycleMarks): solid green where the slope
      // rule detected a watering (its clock restarts there), dashed grey where the probe went into soil. Labels
      // are skipped where they would collide.
      let lastMarkLabelX = -Infinity;
      for (const m of chartOptions.markers || []) {
        if (m.t < tMin || m.t > tMax) continue;
        const mx = x(m.t);
        const watering = m.kind === "watering";
        const markColor = watering ? "#3ddc97" : "#9aa4b2";
        const mark = document.createElementNS(ns, "line");
        mark.setAttribute("x1", mx);
        mark.setAttribute("x2", mx);
        mark.setAttribute("y1", padT);
        mark.setAttribute("y2", padT + plotH);
        mark.setAttribute("stroke", markColor);
        mark.setAttribute("stroke-width", watering ? "1.5" : "1");
        if (!watering) mark.setAttribute("stroke-dasharray", "4,4");
        svg.appendChild(mark);
        if (mx - lastMarkLabelX > 70) {
          const nearEnd = mx > width - padR - 70;
          const label = document.createElementNS(ns, "text");
          label.setAttribute("x", nearEnd ? mx - 4 : mx + 4);
          label.setAttribute("y", padT + 10);
          label.setAttribute("text-anchor", nearEnd ? "end" : "start");
          label.setAttribute("class", "chart-axis");
          label.style.fill = markColor;
          label.textContent = watering ? "watering detected" : "in soil";
          svg.appendChild(label);
          lastMarkLabelX = mx;
        }
      }

      // 2026-12-15 (maintainer: "add like ticks on the bottom that show days since detected waterings"): one tick
      // per whole day after each cycle mark, counting again from 1 at the next mark. The cloud also sends the last
      // mark before the range, so a range that starts mid-cycle still counts from that watering.
      if (dayRow) {
        const dayMs = 86400000;
        const rowY = padT + plotH;
        const anchors = (chartOptions.markers || []).filter(m => m.t <= tMax).sort((a, b) => a.t - b.t);
        const rowLabel = document.createElementNS(ns, "text");
        rowLabel.setAttribute("x", padL - 6);
        rowLabel.setAttribute("y", rowY + 15);
        rowLabel.setAttribute("text-anchor", "end");
        rowLabel.setAttribute("class", "chart-axis");
        rowLabel.textContent = anchors.length ? "days" : "";
        svg.appendChild(rowLabel);
        let lastDayLabelX = -Infinity;
        let drawn = 0;
        anchors.forEach((a, k) => {
          const next = k + 1 < anchors.length ? anchors[k + 1].t : Infinity;
          for (let d = 1; a.t + d * dayMs < next && a.t + d * dayMs <= tMax; d++) {
            const t = a.t + d * dayMs;
            if (t < tMin) continue;
            const dx = x(t);
            const tick = document.createElementNS(ns, "line");
            tick.setAttribute("x1", dx);
            tick.setAttribute("x2", dx);
            tick.setAttribute("y1", rowY);
            tick.setAttribute("y2", rowY + 5);
            tick.setAttribute("stroke", "#3ddc97");
            tick.setAttribute("stroke-opacity", "0.7");
            svg.appendChild(tick);
            drawn++;
            if (dx - lastDayLabelX >= 24 && dx <= width - padR - 8) {
              const label = document.createElementNS(ns, "text");
              label.setAttribute("x", dx);
              label.setAttribute("y", rowY + 15);
              label.setAttribute("text-anchor", "middle");
              label.setAttribute("class", "chart-axis");
              label.style.fill = "#3ddc97";
              label.textContent = d + "d";
              svg.appendChild(label);
              lastDayLabelX = dx;
            }
          }
        });
        // A range shorter than a day between ticks: say where it sits instead.
        const last = anchors[anchors.length - 1];
        if (!drawn && last) {
          const label = document.createElementNS(ns, "text");
          label.setAttribute("x", width - padR);
          label.setAttribute("y", rowY + 15);
          label.setAttribute("text-anchor", "end");
          label.setAttribute("class", "chart-axis");
          label.style.fill = "#3ddc97";
          label.textContent = ((tMax - last.t) / dayMs).toFixed(1) + " d since " + (last.kind === "watering" ? "watering" : "in soil");
          svg.appendChild(label);
        }
      }

      const RAW_COLOR = "#f5a742";
      if (drawRaw) {
        // Drawn before the primary path so the (usually noisier) raw line sits visually
        // behind the smoothed one where they overlap, rather than obscuring it.
        const rawPoints = points.filter((p) => p.raw != null);
        const rawPath = document.createElementNS(ns, "path");
        rawPath.setAttribute("d", rawPoints.map((p, i) => `${i === 0 ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.raw).toFixed(1)}`).join(" "));
        rawPath.setAttribute("fill", "none");
        rawPath.setAttribute("stroke", RAW_COLOR);
        rawPath.setAttribute("stroke-width", "1.5");
        rawPath.setAttribute("stroke-dasharray", "3,3");
        rawPath.setAttribute("stroke-linejoin", "round");
        rawPath.setAttribute("stroke-linecap", "round");
        rawPath.setAttribute("opacity", "0.85");
        svg.appendChild(rawPath);
      }

      if (hasRaw) {
        // Legend reflects whichever series the toggle buttons currently leave on screen -
        // trend, when present, is not gated by either button so it's always listed.
        const legendParts = [];
        if (drawSmoothed) legendParts.push(hasTrend ? (chartOptions.primaryLabel || "corrected") : `solid ${chartOptions.primaryLabel || "displayed"}`);
        if (drawRaw) legendParts.push(hasTrend ? (chartOptions.rawLabel || "raw") : `dashed ${chartOptions.rawLabel || "raw (unsmoothed)"}`);
        if (hasTrend) legendParts.push(chartOptions.trendLabel || "trend");
        const legend = document.createElementNS(ns, "text");
        legend.setAttribute("x", width - padR);
        legend.setAttribute("y", padT + 10);
        legend.setAttribute("text-anchor", "end");
        legend.setAttribute("class", "chart-axis");
        legend.textContent = legendParts.join(" | ");
        svg.appendChild(legend);
      }

      if (drawSmoothed) {
        const path = document.createElementNS(ns, "path");
        path.setAttribute("d", points.map((p, i) => {
          const move = i === 0 || (chartOptions.maxGapMs && p.t - points[i - 1].t > chartOptions.maxGapMs);
          return `${move ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.v).toFixed(1)}${move && chartOptions.maxGapMs ? " l0,0" : ""}`;
        }).join(" "));
        path.setAttribute("fill", "none");
        path.setAttribute("stroke", color);
        path.setAttribute("stroke-width", hasTrend ? "1.25" : "2");
        path.setAttribute("stroke-linejoin", "round");
        path.setAttribute("stroke-linecap", "round");
        if (hasTrend) path.setAttribute("opacity", "0.65");
        svg.appendChild(path);
        for (const p of points) {
          if (!p.alertStart) continue;
          const dot = document.createElementNS(ns, "circle");
          dot.setAttribute("cx", x(p.t));
          dot.setAttribute("cy", y(p.v));
          dot.setAttribute("r", 4);
          dot.setAttribute("fill", "#ffad39");
          svg.appendChild(dot);
        }
      }

      if (hasTrend) {
        const trendPoints = points.filter((p) => p.trend != null);
        const trendPath = document.createElementNS(ns, "path");
        trendPath.setAttribute("d", trendPoints.map((p, i) => `${i === 0 ? "M" : "L"}${x(p.t).toFixed(1)},${y(p.trend).toFixed(1)}`).join(" "));
        trendPath.setAttribute("fill", "none");
        trendPath.setAttribute("stroke", chartOptions.trendColor || "#63d59b");
        trendPath.setAttribute("stroke-width", "3");
        trendPath.setAttribute("stroke-linejoin", "round");
        trendPath.setAttribute("stroke-linecap", "round");
        svg.appendChild(trendPath);
      }

      const last = points[points.length - 1];
      if (drawSmoothed) {
        const endDot = document.createElementNS(ns, "circle");
        endDot.setAttribute("cx", x(last.t));
        endDot.setAttribute("cy", y(last.v));
        endDot.setAttribute("r", 5);
        endDot.setAttribute("fill", color);
        endDot.setAttribute("stroke", "#17212b");
        endDot.setAttribute("stroke-width", 2);
        svg.appendChild(endDot);
      }

      if (hasTrend && last.trend != null) {
        const trendEndDot = document.createElementNS(ns, "circle");
        trendEndDot.setAttribute("cx", x(last.t));
        trendEndDot.setAttribute("cy", y(last.trend));
        trendEndDot.setAttribute("r", 5);
        trendEndDot.setAttribute("fill", chartOptions.trendColor || "#63d59b");
        trendEndDot.setAttribute("stroke", "#17212b");
        trendEndDot.setAttribute("stroke-width", 2);
        svg.appendChild(trendEndDot);
      }

      if (drawRaw && last.raw != null) {
        const rawEndDot = document.createElementNS(ns, "circle");
        rawEndDot.setAttribute("cx", x(last.t));
        rawEndDot.setAttribute("cy", y(last.raw));
        rawEndDot.setAttribute("r", 3.5);
        rawEndDot.setAttribute("fill", RAW_COLOR);
        rawEndDot.setAttribute("stroke", "#17212b");
        rawEndDot.setAttribute("stroke-width", 1.5);
        svg.appendChild(rawEndDot);
      }

      const crosshair = document.createElementNS(ns, "line");
      crosshair.setAttribute("y1", padT);
      crosshair.setAttribute("y2", height - padB);
      crosshair.setAttribute("class", "chart-crosshair");
      svg.appendChild(crosshair);

      // Follows whichever series the toggle buttons actually leave drawn, so it never floats
      // over a hidden line with nothing on screen for it to be pointing at.
      const hoverValue = (p) => (drawSmoothed || p.raw == null ? p.v : p.raw);
      const hoverColor = drawSmoothed ? color : RAW_COLOR;
      const hoverDot = document.createElementNS(ns, "circle");
      hoverDot.setAttribute("r", 4);
      hoverDot.setAttribute("fill", hoverColor);
      hoverDot.setAttribute("stroke", "#17212b");
      hoverDot.setAttribute("stroke-width", 2);
      hoverDot.setAttribute("opacity", 0);
      svg.appendChild(hoverDot);

      const hitRect = document.createElementNS(ns, "rect");
      hitRect.setAttribute("x", padL);
      hitRect.setAttribute("y", padT);
      hitRect.setAttribute("width", plotW);
      hitRect.setAttribute("height", plotH);
      hitRect.setAttribute("fill", "transparent");
      svg.appendChild(hitRect);

      function nearest(clientX) {
        const rect = svg.getBoundingClientRect();
        const svgX = ((clientX - rect.left) / rect.width) * width;
        const t = tMin + ((svgX - padL) / plotW) * tSpan;
        let lo = 0, hi = points.length - 1;
        while (lo < hi) {
          const mid = (lo + hi) >> 1;
          if (points[mid].t < t) lo = mid + 1; else hi = mid;
        }
        if (lo > 0 && Math.abs(points[lo - 1].t - t) < Math.abs(points[lo].t - t)) lo -= 1;
        return points[lo];
      }

      hitRect.addEventListener("pointermove", (evt) => {
        const p = nearest(evt.clientX);
        crosshair.setAttribute("x1", x(p.t));
        crosshair.setAttribute("x2", x(p.t));
        crosshair.setAttribute("opacity", 1);
        hoverDot.setAttribute("cx", x(p.t));
        hoverDot.setAttribute("cy", y(hoverValue(p)));
        hoverDot.setAttribute("opacity", 1);
        const wrapRect = svg.parentElement.getBoundingClientRect();
        tooltip.style.left = (evt.clientX - wrapRect.left) + "px";
        tooltip.style.top = (evt.clientY - wrapRect.top) + "px";
        tooltip.style.opacity = 1;
        tooltip.querySelector(".tt-value").textContent = hasTrend && p.trend != null
          ? `${chartOptions.trendLabel || "trend"} ${formatHistoryValue(p.trend, unit)}; ${chartOptions.primaryLabel || "corrected"} ${formatHistoryValue(p.v, unit)}; ${chartOptions.rawLabel || "raw"} ${formatHistoryValue(p.raw, unit)}`
          : hasRaw && p.raw != null
            ? `${formatHistoryValue(p.v, unit)} (raw ${formatHistoryValue(p.raw, unit)})`
            : formatHistoryValue(p.v, unit) + (chartOptions.detail ? " · " + chartOptions.detail(p) : "");
        tooltip.querySelector(".tt-time").textContent = new Date(p.t).toLocaleString();
      });
      hitRect.addEventListener("pointerleave", () => {
        crosshair.setAttribute("opacity", 0);
        hoverDot.setAttribute("opacity", 0);
        tooltip.style.opacity = 0;
      });

      const latestValueText = hasTrend && last.trend != null
        ? `${chartOptions.trendLabel || "trend"} ${formatHistoryValue(last.trend, unit)}; corrected ${formatHistoryValue(last.v, unit)}`
        : hasRaw && last.raw != null
          ? `${formatHistoryValue(last.v, unit)} (raw ${formatHistoryValue(last.raw, unit)})`
          : formatHistoryValue(last.v, unit);
      latestEl.textContent = `latest ${latestValueText} · ${new Date(last.t).toLocaleString()}`;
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
      const previous = select.value;
      select.innerHTML = options.map(([id, label]) => `<option value="${id}">${escapeHtml(label)}</option>`).join("");
      if (previous && options.some(([id]) => String(id) === previous)) {
        select.value = previous;
      }
    }

    // The edge function probes the selected window's row count before downloading its
    // payload and returns at most 2400 evenly spaced readings. Sparse windows keep every
    // row; dense windows (such as Alocasia GP's >100k-row week) return one row out of every
    // N. 2400 is three points per horizontal pixel on this 800px chart, so transmitting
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
      if (includeDrying && !beforeId) query += "&dryingRate=1&waterLine=" + encodeURIComponent(waterLineFor(sensor));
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

    async function loadHistoryInner(isCurrent) {
      populateHistorySensorSelect();
      const sensor = $("historySensorSelect").value;
      if (Number(sensor) !== lastHistorySensor) {
        $("historyDryingSection").classList.add("hidden");
        $("historyWaterLeftSection").classList.add("hidden");
      }
      if (!sensor) {
        if (isCurrent()) $("historyNotice").textContent = "No probes seen yet.";
        return;
      }

      // Custom range is extra, alongside the hour presets, not a replacement - the API still
      // only understands "sinceHours back from now" plus an optional untilMs upper bound, so
      // a custom start date gets converted into however many hours back from *now* it is.
      let hours, untilMs;
      if ($("historyRangeSelect").value === "custom") {
        const startVal = $("historyCustomStart").value;
        const endVal = $("historyCustomEnd").value;
        if (!startVal || !endVal) {
          if (isCurrent()) $("historyNotice").textContent = "Pick both a start and end date, then Apply.";
          return;
        }
        const startMs = new Date(startVal + "T00:00:00").getTime();
        // End date is inclusive through the end of that day, not just midnight at its start.
        const endMs = new Date(endVal + "T23:59:59.999").getTime();
        if (!Number.isFinite(startMs) || !Number.isFinite(endMs) || endMs < startMs) {
          if (isCurrent()) $("historyNotice").textContent = "End date must be on or after the start date.";
          return;
        }
        hours = Math.max(1, Math.ceil((Date.now() - startMs) / 3600_000));
        untilMs = endMs;
      } else {
        hours = $("historyRangeSelect").value;
        untilMs = null;
      }
      const now = Date.now();
      const from = untilMs ? new Date($("historyCustomStart").value + "T00:00:00").getTime() : now - hours * 3600000;
      const until = Math.min(untilMs || now, now);
      const key = [claimInfo?.receiverId, sensor, hours, untilMs, Math.floor(now / 3600000), waterLineFor(sensor)].join("|");
      const includeDrying = dryingCache?.key !== key;
      if (includeDrying) {
        $("historyDryingSection").classList.add("hidden");
        $("historyWaterLeftSection").classList.add("hidden");
      }
      let dryingSeries = includeDrying ? null : dryingCache.series;
      let waterLeftSeries = includeDrying ? null : dryingCache.waterLeft;
      let markSeries = includeDrying ? null : dryingCache.marks;
      if (isCurrent()) $("historyNotice").textContent = "Loading...";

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
          if (!response.ok || !body.ok) {
            $("historyNotice").textContent = body.error || ("HTTP " + response.status);
            renderHistoryChart("historyMoistureChart", "historyMoistureTooltip", "historyMoistureLatest", [], "#3987e5", "");
            renderHistoryChart("historyBatteryChart", "historyBatteryTooltip", "historyBatteryLatest", [], "#199e70", "%");
            $("historyTempSection").classList.add("hidden");
            $("historyRawFdcSection").classList.add("hidden");
            $("historyBareTankSection").classList.add("hidden");
            $("historyFdcReferenceSection").classList.add("hidden");
            $("historyTemperatureCompensatedSection").classList.add("hidden");
            ["Msv4Coupled", "Msv4DieTemp", "Msv4Cd", "Msv4Rsoil", "Msv4Rsoil25", "Msv4Cm",
              "Msv4RelativeResidual", "Msv4Cp", "Rssi"]
              .forEach((name) => $(`history${name}Section`).classList.add("hidden"));
            return;
          }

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
          $("historyNotice").textContent = sampleEvery > 1 && totalReadings != null
            ? `Loading... ${pages.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (every ${sampleEvery})`
            : `Loading... ${pages.length.toLocaleString()} readings so far`;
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
        let historySummary = sampleEvery > 1 && totalReadings != null
          ? `${rows.length.toLocaleString()} plotted from ${totalReadings.toLocaleString()} readings (sampled every ${sampleEvery})`
          : `${rows.length.toLocaleString()} readings`;
        if (truncated) {
          historySummary += " (hit the safety limit - older data in this range wasn't loaded)";
        }
        $("historyNotice").textContent = historySummary;
        // `moisture` is always the raw, unsmoothed receiver-derived measurement (and
        // raw_battery_mv/raw_charging alongside it from migration 032 onward) - both charts
        // are recomputed from that raw signal by renderHistoryFromCache()/the Smoothing panel
        // rather than read straight from the receiver's own baked-in display_moisture/
        // battery_percent, so a filter change applies retroactively to everything just loaded.
        lastHistoryRows = rows;
        lastHistorySensor = Number(sensor);
        // The shared axis runs from the first reading in the selected range (so a probe newer than the range, or "All
        // time", leaves no blank left side) to the end of the range. The last reading can be a moment past `until`:
        // that was this browser's clock before the fetch, and received_at is the server's.
        historyTimeRange = rows.length ? {
          from: new Date(rows[0].received_at).getTime(),
          until: Math.max(until, new Date(rows[rows.length - 1].received_at).getTime()),
        } : { from, until };
        renderHistoryFromCache();
        if (Array.isArray(dryingSeries)) dryingCache = { key, series: dryingSeries, waterLeft: waterLeftSeries, marks: markSeries };
        const { from: axisFrom, until: axisUntil } = historyTimeRange;
        renderWaterLeftHistory(waterLeftSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
        renderDryingHistory(dryingSeries, rows.some(isMsv4Row), axisFrom, axisUntil, markSeries || []);
      } catch (err) {
        if (isCurrent()) $("historyNotice").textContent = "Fetch failed: " + err.message;
      }
    }

    // Forces one sensor's learned range back into "learning" mode from fresh data (see
    // docs/STATUS_HANDOFF.md's redesign item 3) - for cases like moving a probe to a new
    // plant/pot, where the old learned range no longer means anything. Server-side, this
    // just moves the calibration window's lower bound forward (msv2_reset_sensor_calibration);
    // History-tab data is untouched. Same share-token pattern as loadHistory.
    async function resetSensorCalibration(button) {
      const index = button.dataset.index;
      const sensorId = Number(button.dataset.sensor);
      if (!confirm("Reset the learned moisture range for this plant? It will show as \"learning\" again until enough new data comes in.")) {
        return;
      }
      const status = document.querySelector(`[data-reset-status="${index}"]`);
      button.disabled = true;
      if (status) status.textContent = "Resetting...";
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
        if (status) status.textContent = "Reset. Refreshing calibration - this plant will show as \"learning\" within about 10 seconds, then relearn from new data.";
        await loadReadings();
        renderStatus();
      } catch (err) {
        if (status) status.textContent = "Reset failed: " + err.message;
      } finally {
        button.disabled = false;
      }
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
        // 2026-12-17: the watering timer. Days between waterings for this pot; blank = off.
        const waterDaysValue = waterDaysFor(card) ? String(waterDaysFor(card)) : "";
        const temperatureCompensation = ["off", "learning", "active"].includes(
          card.moisture?.temperatureCompensation)
          ? card.moisture.temperatureCompensation
          : "learning";
        const item = document.createElement("details");
        item.className = "editor-card plant-edit";
        item.open = index === openIndex || config.cards.length === 1;
        item.innerHTML = `
          <summary><span data-name>${escapeHtml(card.plant || "Plant " + (index + 1))}</span><small>Probe <span data-number>${card.sensor || index + 1}</span></small></summary>
          <div class="fields">
            <label class="wide">Plant name<input data-field="plant" data-index="${index}" value="${escapeAttr(card.plant || "")}" maxlength="24"></label>
            <label>Probe number<input type="number" min="1" max="16" data-field="sensor" data-index="${index}" value="${card.sensor || index + 1}"></label>
            <label>Plant picture<select data-field="art" data-index="${index}">${options(artOptions, card.art || "sprout_pot")}</select>${artPreview(card.art || "sprout_pot", "editor-art-preview")}</label>
            <label class="wide auto-choice"><input type="checkbox" data-field="auto" data-index="${index}" ${autoEnabled ? "checked" : ""}>Learn wet and dry levels automatically</label>
            <div class="wide fields manual-settings ${autoEnabled ? "hidden" : ""}">
              <p class="wide">Choose a plant type to fill in both readings. For MSV4 watering reminders, turn on automatic learning above.</p>
              <label class="wide">Plant type<select data-field="preset" data-index="${index}">${presetOptions(presetName)}</select></label>
              <label>Dry reading<input type="number" min="0" max="4095" data-field="dry" data-index="${index}" value="${dry}"></label>
              <label>Wet reading<input type="number" min="0" max="4095" data-field="wet" data-index="${index}" value="${wet}"></label>
            </div>
            <details class="auto-settings ${autoEnabled ? "" : "hidden"}">
              <summary>Watering reminders · MSV4</summary>
              <label>Days after watering<input type="number" min="1" max="60" step="1" placeholder="Use soil readings" data-field="waterDays" data-index="${index}" value="${waterDaysValue}"></label>
              <p data-timer-help></p>
              <label class="line-setting">Water left for a reminder (%)<input type="number" min="5" max="60" step="1" placeholder="10" data-field="waterLine" data-index="${index}" value="${waterLineValue}">
                <span>Default 10%. A higher number reminds you sooner. The reminder stays on until watering.</span></label>
            </details>
            <details>
              <summary>Advanced settings</summary>
              <label>Temperature correction · MSV3<select data-field="temperatureCompensation" data-index="${index}">${options(temperatureCompensationOptions, temperatureCompensation)}</select></label>
              <div class="reset-row auto-settings ${autoEnabled ? "" : "hidden"}">
                <button type="button" class="ghost" data-action="reset-cal" data-index="${index}" data-sensor="${card.sensor || index + 1}">Reset calibration</button>
                <span class="editor-reset-status" data-reset-status="${index}">Learn wet and dry levels again from today. Your history stays saved.</span>
              </div>
            </details>
            <button type="button" class="ghost" data-action="delete" data-index="${index}">Remove plant</button>
          </div>
        `;
        updateEditor(item);
        editorList.appendChild(item);
      });
    }

    function updateEditor(item) {
      const field = name => item.querySelector('[data-field="' + name + '"]');
      const auto = field("auto").checked;
      const timer = Number(field("waterDays").value) > 0;
      item.querySelectorAll(".manual-settings input, .manual-settings select").forEach(el => el.disabled = auto);
      field("waterDays").disabled = !auto;
      field("waterLine").disabled = !auto || timer;
      const reset = item.querySelector('[data-action="reset-cal"]');
      const changed = Number(reset.dataset.sensor) !== Number(field("sensor").value);
      reset.closest(".reset-row").classList.toggle("hidden", !auto || changed);
      item.querySelector(".manual-settings").classList.toggle("hidden", auto);
      item.querySelectorAll(".auto-settings").forEach(el => el.classList.toggle("hidden", !auto));
      item.querySelector(".line-setting").classList.toggle("hidden", timer);
      item.querySelector("[data-timer-help]").textContent = timer
        ? "The timer replaces soil-based reminders. It starts when the probe goes into the soil, and every watering or soaking rain restarts it. Clear the number to switch back."
        : "Leave this empty for soil-based reminders. Enter 1–60 days to use a timer after each watering instead.";
      const n = Number(field("sensor").dataset.index) + 1;
      item.querySelector("[data-name]").textContent = field("plant").value.trim() || "Plant " + n;
      item.querySelector("[data-number]").textContent = field("sensor").value || n;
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
          if (input.value.trim() !== "" && Number.isFinite(days) && days > 0) {
            card.moisture.waterDays = Math.round(Math.max(1, Math.min(60, days)));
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
      config = collectConfig();
      if (!Array.isArray(config.cards)) config.cards = [];
      if (config.cards.length >= MAX_PLANTS) {
        $("setupNotice").textContent = "Limit reached: the display supports up to 16 plants.";
        return;
      }
      const sensor = nextSensorId(config.cards);
      config.cards.push({
        sensor,
        plant: "Plant " + sensor,
        art: "sprout_pot",
        moisture: { dry: 120, wet: 175, temperatureCompensation: "learning" }
      });
      syncLayoutWithCards(config);
      renderEditors(config.cards.length - 1);
      $("editorList").lastElementChild.querySelector("[data-field=plant]").focus();
      renderStatus();
      renderDiagnostics();
      $("setupNotice").textContent = "Plant added. Save to update the display.";
    }

    async function saveConfig(event) {
      event.preventDefault();
      // Collect into a local candidate, not the shared `config` - mutating the shared
      // one before the save is confirmed made a failed/rejected save (e.g. an expired
      // admin session) look like it took effect: the Status tab reads `config` too, so
      // it would show the new range even though the receiver's file never changed.
      const candidate = collectConfig();
      if (candidate.cards.length > MAX_PLANTS) {
        $("setupNotice").textContent = "Delete extra plants before saving. The display supports up to 16 plants.";
        return;
      }
      const sensorIds = candidate.cards.map((card) => Number(card.sensor || 0));
      const duplicateSensorId = sensorIds.find((id, index) => sensorIds.indexOf(id) !== index);
      if (duplicateSensorId) {
        $("setupNotice").textContent = `Probe ID ${duplicateSensorId} is used by more than one card - give each plant a unique Probe ID before saving.`;
        return;
      }
      $("saveState").textContent = "Saving...";
      try {
        const response = await fetch("/ui", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify(candidate)
        });
        if (!response.ok) {
          throw new Error(await parseErrorText(response));
        }
        config = candidate;
        await loadConfig();
        $("saveState").textContent = "Saved";
        $("setupNotice").textContent = "Saved to display.";
        renderStatus();
        setTimeout(() => $("saveState").textContent = "", 1600);
      } catch (err) {
        $("saveState").textContent = "";
        $("setupNotice").textContent = "Save failed: " + err.message;
      }
    }

    function escapeHtml(value) {
      return String(value).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
    }

    function escapeAttr(value) {
      return escapeHtml(value).replace(/`/g, "&#96;");
    }

    $("statusTab").addEventListener("click", () => setTab("status"));
    $("setupTab").addEventListener("click", () => setTab("setup"));
    $("diagnosticsTab").addEventListener("click", () => setTab("diagnostics"));
    $("historyTab").addEventListener("click", () => { setTab("history"); loadHistory(); });
    $("benchTab").addEventListener("click", () => setTab("bench"));
    $("historySensorSelect").addEventListener("change", loadHistory);
    $("historyRangeSelect").addEventListener("change", () => {
      $("historyCustomRangeRow").classList.toggle("hidden", $("historyRangeSelect").value !== "custom");
      loadHistory();
    });
    $("historyCustomApply").addEventListener("click", loadHistory);

    // Smoothing panel: initialize from whatever was last saved (or firmware defaults), then
    // recompute both charts straight from the already-cached raw rows on every edit - no
    // refetch, matching the "on the fly" point of the whole panel.
    writeSmoothingFormValues(loadSmoothingParams());
    for (const fieldId of Object.values(SMOOTHING_FIELD_IDS)) {
      $(fieldId).addEventListener("input", renderHistoryFromCache);
      // On commit (blur/Enter), snap the field to its actual clamped value - e.g. typing
      // "9999" into a field bounded to 100 should visibly settle on "100" once the user is
      // done, not silently chart against 100 while still displaying "9999".
      $(fieldId).addEventListener("change", () => writeSmoothingFormValues(readSmoothingFormValues()));
    }
    $("smoothingResetButton").addEventListener("click", () => {
      writeSmoothingFormValues(SMOOTHING_DEFAULTS);
      renderHistoryFromCache();
    });
    writeChartVisibilityButtons();
    $("toggleSmoothedButton").addEventListener("click", () => toggleChartSeries("smoothed"));
    $("toggleRawButton").addEventListener("click", () => toggleChartSeries("raw"));
    writeBatteryHistoryUnitButtons(false);
    $("historyBatteryPercentButton").addEventListener("click", () => setBatteryHistoryUnit("percent"));
    $("historyBatteryMvButton").addEventListener("click", () => setBatteryHistoryUnit("mv"));
    $("wifiRefreshButton").addEventListener("click", loadWifi);
    $("wifiSaveButton").addEventListener("click", saveWifi);
    $("wifiForgetButton").addEventListener("click", forgetWifi);
    $("wifiLocalOnlyInput").addEventListener("change", updateWifiControls);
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
    $("claimRefreshButton").addEventListener("click", loadClaim);
    $("copyReceiverIdButton").addEventListener("click", () => copyText(claimInfo?.receiverId, "Receiver ID copied."));
    $("copyClaimCodeButton").addEventListener("click", () => copyText(claimInfo?.claimCode, "Claim code copied."));
    $("copyClaimUrlButton").addEventListener("click", () => copyText(claimInfo?.claimUrl, "Hosted app link copied."));
    $("openClaimUrlButton").addEventListener("click", () => {
      if (claimInfo?.claimUrl) window.location.href = claimInfo.claimUrl;
    });
    $("cloudRefreshButton").addEventListener("click", loadCloud);
    $("reloadButton").addEventListener("click", async () => {
      try {
        await loadConfig();
        await loadReadings();
        await loadWifi();
        await loadClaim();
        await loadCloud();
        await loadSound();
        await loadOrientation();
      } catch (error) {
        $("setupNotice").textContent = "Reload failed: " + (error.message || String(error));
      }
    });
    $("addPlantButton").addEventListener("click", addPlantCard);
    $("configForm").addEventListener("submit", saveConfig);
    $("editorList").addEventListener("input", event => {
      if (event.target.dataset.field) updateEditor(event.target.closest(".plant-edit"));
    });
    $("editorList").addEventListener("change", (event) => {
      const input = event.target;
      if (input.dataset.field === "art") {
        const preview = input.closest("label").querySelector(".editor-art-preview");
        if (preview) preview.src = artSrc(input.value);
        return;
      }
      if (input.dataset.field === "auto") {
        updateEditor(input.closest(".plant-edit"));
        return;
      }
      if (input.dataset.field !== "preset") return;
      const preset = presets[input.value];
      if (!preset || preset.dry == null) return;
      const index = input.dataset.index;
      document.querySelector(`[data-field="dry"][data-index="${index}"]`).value = preset.dry;
      document.querySelector(`[data-field="wet"][data-index="${index}"]`).value = preset.wet;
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
      if (!confirm("Remove this plant from the display? Save to confirm your changes.")) return;
      config = collectConfig();
      config.cards.splice(index, 1);
      syncLayoutWithCards(config);
      renderEditors();
      renderStatus();
      renderDiagnostics();
      $("setupNotice").textContent = "Plant deleted. Save to update the display.";
    });

    if ("serviceWorker" in navigator) {
      navigator.serviceWorker.register("/sw.js").catch(() => {});
    }

    (async function init() {
      try {
        await loadConfig();
        await loadReadings();
        await loadWifi();
        await loadClaim();
        await loadCloud();
        await loadSound();
        await loadOrientation();
        setInterval(loadReadings, 3000);
        setInterval(sendTime, 60000);
        setInterval(() => {
          if (!$("historyView").classList.contains("hidden") && !historyLoadInFlight) loadHistory();
        }, 30000);
      } catch (error) {
        $("statusText").textContent = "Could not load board";
        $("setupNotice").textContent = error.message || String(error);
      }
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
