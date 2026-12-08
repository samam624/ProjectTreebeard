# Sensor 1 (outdoor MSV2) against local weather, 2026-12-07

**Question (maintainer):** sensor 1 has been outdoors for months. Do its readings match local
rain and air temperature?

Physical state is from `MSV3/fleet.json` `non_msv3_nodes`, re-stated by the maintainer today
("outside for months"). The sensor is outdoors in the thaumatophilum pot, on battery, with the
MSV2 interdigitated electrode and the alternating-drive RC readout.

Data: cloud history from 08-23 to 12-07 (gap 10-01..10-06). Reading = 500 - kHz, so higher means
wetter, taken as the hourly median. Weather comes from two sources. The Open-Meteo reanalysis is
a model grid and gives hourly rain and temperature. The NOAA co-op station USC00042294 is a daily
gauge read in the morning; it is missing 11-19 and 11-20.
Script: `MSV2/scripts/sensor1_weather_compare.py`.
Figure: [sensor1_vs_weather.png](../../data/sensor_logs/studies/weather/sensor1_vs_weather.png).

## Rain: yes, as an event detector (measured)

The first rain on the gauge was 10-21. The model's rain on 08-24 and 09-03 was not on the gauge.

- **Since 10-21, every rain of about 3 mm or more produced a wetting step.** That is 11 of 11
  events. The one weak response was 10-21 (+12), when the pot was already near its wet level (329)
  at the end of a dry-season drift.
- **Since 10-21, every wetting step of 15 counts or more fell in a rain.** The one exception,
  11-30 23:00 (+17, about two of this probe's steps), came during 0.3-1 mm of drizzle.
- The 9 steps before 10-21 had no rain on the gauge. They are hand waterings, or the pot was not
  yet outdoors.
- **The size of a rise does not track the rain amount.** 3 mm (11-20) gave +44 and 70 mm (11-18)
  gave +55. Peaks saturate at 350-375. The pot returns to 298-315 within 1-2 days of every rain,
  even when the grid's 0-7 cm soil moisture stays high for weeks. So the sensor reports
  "it rained", not "how much".

## Air temperature: a small within-day effect (measured), no day-to-day effect

Clean hours are those at least 48 h after any rain or step: 1281 hours on 72 days.

- **Within a day, the reading falls as the air warms.** Spearman -0.55 for the deviation from the
  day's median against the deviation from the day's mean temperature. The slope is -0.27 counts/°C
  and the correlation is strongest with temperature 0-2 h earlier. The daily swing is 4-7 counts
  over an 11-14 °C swing, under one quantization step (8-12 kHz) of this probe.
- **From day to day, no.** Clean-day medians against daily mean temperature: Spearman -0.20
  (p 0.20) before 10-21 and -0.17 (p 0.38) after it.

The dry baseline climbed from 253 (September) to 278 (October to mid-November) to 298 (December).
Explaining that climb by temperature would take about -3.5 counts/°C, 13 times the within-day
slope. **Inferred, not measured:** the climb is the pot drying less in the wet season (ET0 falls
from about 5 to 1 mm/day, and rain comes every few days), not a temperature effect.

## For the watering logic

This sensor already serves as a rain/watering clock, as the maintainer described on 11-16: big
water resets it. The cloud's 11-19 note listed 10-22, 11-03, 11-13 and 11-15 as "real wettings";
the gauge shows all four were rain.
