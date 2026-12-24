"""The WATER NOW rule as it ran from 2026-12-15 to 2026-12-23, for the dated replay scripts.

Reference speed fixed 84 h after the watering, 20 % held 12 h with water left <= 25 %, a 14-day backstop with no
water-left check, and the water-left curve before its after-watering fix. The live rule is msv4_slope_rule.py; new
work should use that one.
"""
from msv4_slope_rule import *  # noqa: F401,F403
import msv4_slope_rule as _live

SLOPE = _live.SLOPE_84H
WATER_LEFT = {**_live.WATER_LEFT, "FRESH_AFTER_WATERING": False, "DEPTH_MAX": float("inf")}
DEFAULT_WATER_LINE_PERCENT = 20.0


def level_of(water_line_percent) -> float:
    try:
        known = float(water_line_percent) == float(water_line_percent)
    except (TypeError, ValueError):
        known = False
    return _live.level_of(water_line_percent if known else DEFAULT_WATER_LINE_PERCENT)


def water_left_hourly(m, W=WATER_LEFT):
    return _live.water_left_hourly(m, W)


def slope_hourly(m, S=SLOPE, level=None, use_left=True, depth_clock=True, *, water_params=WATER_LEFT):
    return _live.slope_hourly(m, S, level, use_left, depth_clock, water_params=water_params)
