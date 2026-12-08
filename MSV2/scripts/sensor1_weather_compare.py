"""Sensor 1 (outdoor MSV2) against local weather: rain events and air temperature.

Reads the sensor's cloud cache (refresh first with
  python cloud/scripts/fetch_supabase_history.py --receiver MSV2088A3104A7AC --sensor 1 --raw --cache)
and downloads hourly weather (Open-Meteo reanalysis, a model grid) plus the NOAA co-op daily rain
gauge for the same place. Prints the event table and the diurnal temperature check, and writes
data/sensor_logs/studies/weather/sensor1_vs_weather.png.

Reading = 500 - kHz (the card number; higher = wetter), hourly median.
"""
import argparse
import io
import json
import urllib.request
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.dates as mdates
import matplotlib.pyplot as plt
import numpy as np
import pandas as pd
from scipy import stats

ROOT = Path(__file__).resolve().parents[2]
CACHE = ROOT / "data/sensor_logs/cache/MSV2088A3104A7AC/sensor1_raw.csv"
OUT = ROOT / "data/sensor_logs/studies/weather/sensor1_vs_weather.png"
TZ = "America/Los_Angeles"
STEP = 15          # counts above the prior 6 h median = a wetting step (~2 of this probe's steps)
HOURLY = "temperature_2m,precipitation,et0_fao_evapotranspiration"


def get(url):
    with urllib.request.urlopen(url, timeout=60) as r:
        return r.read()


def weather(lat, lon, start, end, station):
    j = json.loads(get(f"https://archive-api.open-meteo.com/v1/archive?latitude={lat}&longitude={lon}"
                       f"&start_date={start}&end_date={end}&hourly={HOURLY}&timezone=UTC"))
    w = pd.DataFrame(j["hourly"])
    w["time"] = pd.to_datetime(w.time, utc=True)
    w = w.set_index("time").dropna(subset=["temperature_2m"])
    g = pd.read_csv(io.BytesIO(get(
        "https://www.ncei.noaa.gov/access/services/data/v1?dataset=daily-summaries"
        f"&stations={station}&startDate={start}&endDate={end}&dataTypes=PRCP&units=metric&format=csv")))
    g["DATE"] = pd.to_datetime(g.DATE)
    return w, g.set_index("DATE").PRCP


def clusters(times, gap):
    out = []
    for t in times:
        if out and t - out[-1][1] <= gap:
            out[-1][1] = t
        else:
            out.append([t, t])
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--lat", type=float, required=True)
    ap.add_argument("--lon", type=float, required=True)
    ap.add_argument("--noaa-station", default="USC00042294")
    ap.add_argument("--rain-season", default="2026-10-21",
                    help="first gauge-confirmed rain; steps before it are hand waterings")
    a = ap.parse_args()

    d = pd.read_csv(CACHE, low_memory=False)
    d["t"] = pd.to_datetime(d.timestamp_iso, format="mixed", utc=True)
    d = d.set_index("t").sort_index().dropna(subset=["raw_moisture_khz"])
    num = (500 - d.raw_moisture_khz).resample("h").median()
    start, end = num.index[0].strftime("%Y-%m-%d"), num.index[-1].strftime("%Y-%m-%d")
    w, gauge = weather(a.lat, a.lon, start, end, a.noaa_station)
    L = pd.DataFrame({"num": num}).join(w, how="left").tz_convert(TZ)
    x, pr = L.num, L.precipitation

    # --- wetting steps vs rain ---------------------------------------------------------------
    step = x - x.shift(1).rolling(6, min_periods=3).median()
    steps = [(s, step[s:e].max()) for s, e in clusters(step[step >= STEP].index, pd.Timedelta("12h"))]
    season = pd.Timestamp(a.rain_season, tz=TZ)
    print("Wetting steps (model rain in the 18 h before):")
    for t, v in steps:
        r = pr[t - pd.Timedelta("18h"):t + pd.Timedelta("1h")].sum()
        tag = "hand? (gauge dry)" if t < season else ("RAIN" if r >= 1 else "NO RAIN")
        print(f"  {t:%m-%d %H:%M}  +{v:3.0f}  rain {r:5.1f} mm  {tag}")
    rains = [(s, e, pr[s:e].sum()) for s, e in clusters(pr[pr > 0.2].index, pd.Timedelta("12h"))]
    rains = [r for r in rains if r[2] >= 1]
    print("Rain events (model) and the sensor's rise:")
    for s, e, tot in rains:
        b = x[s - pd.Timedelta("6h"):s].median()
        m = x[s:e + pd.Timedelta("12h")].max()
        gmm = gauge[s.normalize().tz_localize(None):(e + pd.Timedelta("1D")).normalize().tz_localize(None)].sum()
        print(f"  {s:%m-%d %H:%M}  model {tot:5.1f} mm  gauge {gmm:5.1f} mm  before {b:4.0f}  peak {m:4.0f}  +{m - b:3.0f}")

    # --- diurnal temperature, clean hours only ----------------------------------------------
    wet = (pr > 0.2) | (step >= STEP)
    clean = L[~(wet.astype(float).rolling(48, min_periods=1).max() > 0) & x.notna()].copy()
    day = clean.index.date
    clean["dev"] = clean.num - clean.groupby(day).num.transform("median")
    clean["tdev"] = clean.temperature_2m - clean.groupby(day).temperature_2m.transform("mean")
    r = stats.spearmanr(clean.tdev, clean.dev)
    slope = np.polyfit(clean.tdev, clean.dev, 1)[0]
    print(f"Within-day: {len(clean)} clean hours on {len(set(day))} days, spearman {r.statistic:+.2f}, "
          f"slope {slope:+.2f} counts/C")

    # --- figure ----------------------------------------------------------------------------
    ink, ink2, grid = "#191919", "#666666", "#e6e6e6"
    blue, orange = "#257de0", "#f47230"
    fig, ax = plt.subplots(3, 1, figsize=(13, 8.5), sharex=True,
                           gridspec_kw={"height_ratios": [3, 1.4, 1.4]})
    ax[0].plot(L.index, x, color=blue, lw=1.2)
    for t, v in steps:
        ax[0].plot(t, x.get(t, np.nan), "o", ms=7, mfc="white" if t < season else blue,
                   mec=blue, mew=1.6)
    ax[0].axvspan(L.index[0], season, color="#f4f4f4", zorder=0)
    ax[0].text(L.index[0] + pd.Timedelta("2D"), 372, "no rain on the gauge: steps are hand waterings",
               color=ink2, fontsize=9)
    ax[0].text(season + pd.Timedelta("1D"), 372, "rain season: every step is a rain", color=ink2, fontsize=9)
    ax[0].set_ylabel("sensor 1 reading\n(500 - kHz, higher = wetter)")
    ax[0].set_ylim(240, 385)
    daily = pr.resample("D").sum()
    ax[1].bar(daily.index + pd.Timedelta("12h"), daily, width=0.8, color=blue)
    ax[1].set_ylabel("rain, mm/day\n(Open-Meteo)")
    ax[2].plot(L.index, L.temperature_2m, color=orange, lw=0.7)
    ax[2].set_ylabel("air temp, °C")
    for a_ in ax:
        a_.grid(axis="y", color=grid, lw=0.8)
        a_.spines[["top", "right"]].set_visible(False)
        a_.tick_params(colors=ink2)
    ax[2].xaxis.set_major_locator(mdates.WeekdayLocator(byweekday=0, tz=TZ))
    ax[2].xaxis.set_major_formatter(mdates.DateFormatter("%m-%d", tz=TZ))
    fig.suptitle("Sensor 1 (outdoor MSV2) against local rain and air temperature", color=ink, x=0.01,
                 ha="left", fontsize=13)
    fig.text(0.01, 0.005, "Open circles: wetting steps before the first gauge-confirmed rain. "
             "Filled: steps after it. Reading is the hourly median.", color=ink2, fontsize=8.5)
    fig.tight_layout(rect=(0, 0.02, 1, 1))
    OUT.parent.mkdir(parents=True, exist_ok=True)
    fig.savefig(OUT, dpi=130)
    print("wrote", OUT)


if __name__ == "__main__":
    main()
