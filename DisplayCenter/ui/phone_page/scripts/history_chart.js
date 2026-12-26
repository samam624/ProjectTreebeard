// Draws one History chart. The hosted History page uses this file as it is.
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
