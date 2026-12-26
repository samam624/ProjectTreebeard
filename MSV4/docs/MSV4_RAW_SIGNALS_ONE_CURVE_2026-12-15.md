# Are Rsoil, Cd, Cm and the fit residual one curve? (2026-12-15)

**Question (maintainer, 2026-12-15, looking at sensor 10's Raw signals panel):** every raw signal looks
like the same curve scaled differently; is the fit doing anything, or are Rsoil, Cd, Cm and the fit
residual all the same thing?

**Data:** cloud raw cache, 24 h ending 2026-12-15 18:00 PST, 143-144 wakes per sensor, sensors 10, 11 and
12 (Dugtrio depth test, boards 1/2/3). Tip 17.0-22.5 °C on all three. Script:
`MSV4/research/impedance/msv4_raw_signal_independence.py --end "2026-12-16T02:00:00+00:00" --hours 24`.

## Measured

Each signal split by least squares into a linear drying trend and a tip-temperature term, both as % of the
signal's own mean. "h/°C" is the ratio of the two: a rescaled copy of Rsoil would have Rsoil's value.

| sensor | signal | trend %/h | temp %/°C | h/°C | R² trend+tip | R² vs Rsoil alone |
|---|---|---|---|---|---|---|
| 10 | Rsoil | +0.42 | −1.81 | −4.3 | 0.98 | 1 |
| 10 | Cd | −0.25 | +0.81 | −3.3 | 0.90 | 0.81 |
| 10 | Cm | −0.15 | +0.57 | −3.7 | 0.98 | 0.94 |
| 10 | residual (% of drive) | +0.26 | −0.55 | −2.1 | 0.79 | 0.66 |
| 11 | Rsoil | +0.43 | −1.52 | −3.6 | 0.94 | 1 |
| 11 | Cd | −0.09 | +0.84 | −9.0 | 0.73 | 0.50 |
| 11 | Cm | −0.04 | +0.61 | −17.2 | 0.92 | 0.58 |
| 12 | Rsoil | +0.29 | −1.73 | −6.1 | 0.95 | 1 |
| 12 | Cd | −0.09 | +0.72 | −8.4 | 0.82 | 0.70 |
| 12 | Cm | **+0.04** | +0.68 | **+16.5** | 0.85 | **0.33** |
| 12 | residual (% of drive) | +0.12 | −0.30 | −2.5 | 0.19 | 0.16 |

Wake-to-wake differences, sensor 10: Rsoil vs Cd r = **+0.83**, while their hourly levels have r = **−0.90**.
Cm's differences correlate weakly with either (+0.35, +0.45).

## Reading

- **Two drivers, three parameters.** Over a day all three fitted elements respond to the same two
  physical drivers: the pot drying (Rsoil up, Cd and Cm down) and the tip temperature (Rsoil down
  ~1.5-1.8 %/°C, Cd and Cm up ~0.6-0.8 %/°C). Trend plus tip explains 85-98 % of each. Two drivers
  with similar weights produce curves that look like one shape. That is the soil's response. It does
  not show that the fit is degenerate.
- **Sensor 10 is the case where the weights happen to line up** (h/°C −3.3 to −4.3 for all three), so its
  panel looks like one curve. On sensors 11 and 12 they do not: Cm and Cd carry 4-5× less drying per
  degree than Rsoil, and sensor 12's Cm does not dry at all over this day (+0.04 %/h). It follows
  temperature alone and is only 33 % explained by Rsoil.
- **The fit separates them at the noise level too.** On sensor 10, a wake where the fit puts Rsoil high
  also puts Cd high (difference r +0.83): that is the fit's own Rsoil/Cd trade-off. Across hours they
  move opposite (r −0.90). If the slow curve came from the fit, it would carry the trade-off's sign.
- **The residual is partly built from the other three.** The panel's "% of signal" divides the probe's
  residual (% of drive) by a signal size computed from Rsoil, Cm and Cd
  (`relative_residual_percent()`), so part of its resemblance is by construction. The raw residual still
  rises with drying on sensor 10 (1.31 → 1.39 % of drive). The fit's systematic misfit grows as this
  pot dries. On sensors 11 and 12 it does not track Rsoil (R² 0.25 and 0.16).

## Not tested

A day that moves conductivity without water content, such as a fertilized watering, or contact without
water, such as a push on the blade. In either, Rsoil and Cd/Cm should part. No fertilized MSV4 watering has been
measured; this analysis did not look for blade pushes.
