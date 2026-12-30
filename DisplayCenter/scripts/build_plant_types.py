"""Work out when to water each plant type from the published sources, and write the list the phone page uses.

  python DisplayCenter/scripts/build_plant_types.py          # write what changed
  python DisplayCenter/scripts/build_plant_types.py --check  # exit 1 if a generated file is out of date

Reads data/plant_moisture/plants.json (names), sources.json (trial results and advice), and check_days.json (soil checks). Writes
  DisplayCenter/ui/phone_page/scripts/plant_types.js   the list, for the receiver's page and the hosted one
  data/plant_moisture/PLANT_LIST.md                    the same list to read, with every source

Soil check intervals are sourced independently of trial moisture levels. See data/plant_moisture/README.md.
After a change here run build_phone_page.py and build_dashboard_history.mjs.
"""
from __future__ import annotations

import argparse
import json
import math
import sys
from pathlib import Path
from statistics import median

ROOT = Path(__file__).resolve().parents[2]
DATA = ROOT / "data" / "plant_moisture"
SCRIPT = ROOT / "DisplayCenter" / "ui" / "phone_page" / "scripts" / "plant_types.js"
TABLE = DATA / "PLANT_LIST.md"

# Percent of a full soak: water in the pot, against the water it holds once a soaking has drained (container capacity).
MIX_CAPACITY = 55.0      # % water by volume of a potting mix at container capacity, where a source does not give its own.
                         # The middle of the 45 to 65 % that Bilderback et al. 2005 (HortTechnology 15:747) give for commercial mixes.
AGREE_WITHIN = 5         # points of a full soak: sources agree when their ranges, each widened by this, share a point
SEVERAL = 2              # independent sources that must agree for "Well supported"
AGREE_SHARE = 2 / 3      # and they must be at least this share of all that have a comparable number (or advice in words)
NEAR_WORDS = 0.5         # steps: advice one step apart, such as "evenly moist" and "when the top inch dries", says nearly the same
WET, DRY = 50, 30        # percent of a full soak: watering above WET contradicts "let it dry out", below DRY "keep it moist"

# Advice in words, on five steps. A source's "wait" in sources.json is the lowest and highest step its words fit:
# "keep moist" [1, 1], "let the top inch dry" [2, 2], "never let it dry out completely" [1, 3], "let it dry between waterings" [3, 4].
WAIT = ["keep the soil wet at all times", "keep the soil evenly moist", "water when the top inch or two feels dry",
        "water when the soil is nearly dry all the way through", "let the soil dry out completely before watering"]
WAIT_BETWEEN = ["keep the soil wet or always moist", "keep the soil moist and let only the surface dry", "let the soil dry about halfway before watering",
                "let the soil dry nearly or fully before watering"]

CREDIBLE = {"peer_reviewed": "journal", "extension": "extension service", "government": "government", "thesis": "thesis",
            "botanic_garden": "botanic garden"}


def soak_range(source: dict) -> tuple[float, float] | None:
    """The source's range in percent of a full soak, or None when it cannot be put on that scale."""
    if source["setting"] != "container" or source.get("leave_out"):
        return None
    if source["metric"] == "container_capacity_pct":
        low, high = source["low"], source["high"]
    elif source["metric"] == "vwc_pct":
        capacity = source.get("capacity_vwc_pct") or MIX_CAPACITY
        low, high = (100 * source[k] / capacity for k in ("low", "high"))
    else:
        return None      # tension, depletion and words: not comparable with a potting mix without guessing
    return min(low, 100.0), min(high, 100.0)


def to5(value: float) -> int:
    return int(5 * math.floor(value / 5 + 0.5))


def largest_agreements(ranges: list[tuple], slack: float) -> list[list[tuple]]:
    """The most ranges that share a point when each is widened by slack: every choice of that many, usually one.
    The most is always reached at some range's lower end."""
    sets = {tuple(i for i, r in enumerate(ranges) if r[0] - slack <= p <= r[1] + slack) for p in (r[0] - slack for r in ranges)}
    most = max(map(len, sets))
    return [[ranges[i] for i in s] for s in sorted(sets) if len(s) == most]


def one_voice_each(sources: list[dict], read, join) -> list[tuple]:
    """One range per lab or institution, however many papers it wrote. join says how its own ranges become one."""
    groups: dict[str, list] = {}
    for source in sources:
        found = read(source)
        if found:
            groups.setdefault(source["group"], []).append(found)
    return [join(rs) for rs in groups.values()]


def middle(ranges: list[tuple]) -> tuple[float, float]:
    return median(r[0] for r in ranges), median(r[1] for r in ranges)


def whole(ranges: list[tuple]) -> tuple[float, float]:
    """Everything they cover. For words: an institution whose guides say "moist" and "let the surface dry" allows both."""
    return min(r[0] for r in ranges), max(r[1] for r in ranges)


def well_supported(agree: int, groups: int) -> bool:
    return agree >= SEVERAL and agree >= AGREE_SHARE * groups - 1e-9


def nearest_agreement(spans: list[tuple]) -> tuple[list[tuple], bool, bool]:
    """For words: who agrees, whether that is well supported, and whether only nearly. The same advice comes before nearly the same."""
    for slack in (0, NEAR_WORDS):
        best, *rivals = largest_agreements(spans, slack)
        if not rivals and well_supported(len(best), len(spans)):
            return best, True, slack > 0
    return best, False, False


def count_words(agree: int, groups: int, nearly: bool = False) -> str:
    return (f"{agree}" if agree == groups else f"{agree} of {groups}") + " independent sources " + ("say nearly the same" if nearly else "agree")


def contradicts(found: tuple, step: float) -> bool:
    """Whether trials water at a moisture the growing guides clearly speak against."""
    return step >= 3 and found[0] >= WET or step <= 1 and found[1] <= DRY


def judge(sources: list[dict]) -> dict:
    """The range for one plant and how sure it is."""
    ranges = one_voice_each(sources, soak_range, middle)
    if not ranges:
        return {"range": None, "sure": False, "groups": 0, "agree": 0, "why": "No measured range for pots"}
    best, *rivals = largest_agreements(ranges, AGREE_WITHIN)
    n, k = len(ranges), len(best)
    sure = not rivals and well_supported(k, n)
    # Everything the agreeing sources cover, or everything any source covers. A middle would be a number none of them gave.
    low, high = (to5(v) for v in whole(best if sure else ranges))
    if sure:
        why = count_words(k, n)
    elif n == 1:
        why = "Only one independent source with a number for pots"
    else:
        why = f"{n} independent sources disagree, so the range is wide"
    return {"range": (low, high), "sure": sure, "groups": n, "agree": k, "why": why}


def wait_words(low: float, high: float) -> str:
    """The sentence for a span of steps."""
    if low <= 1 and high == 3:
        return "never let the soil dry out completely"
    step = (low + high) / 2
    return WAIT[int(step)] if step == int(step) else WAIT_BETWEEN[int(step)]


def judge_words(sources: list[dict]) -> dict | None:
    """What the growing guides say about when to water, under the same rule for agreement, or None without any."""
    spans = one_voice_each(sources, lambda s: s.get("wait"), whole)
    if not spans:
        return None
    best, sure, nearly = nearest_agreement(spans)
    n, k = len(spans), len(best)
    if sure or n == 1:       # what they all allow, or the point between two neighboring steps
        low, high = max(r[0] for r in best), min(r[1] for r in best)
        if low > high:
            low = high = (low + high) / 2
    else:
        low, high = (math.floor(2 * median(r[i] for r in spans)) / 2 for i in (0, 1))
        low = high = math.floor(low + high) / 2
    if sure:
        why = count_words(k, n, nearly)
    elif n == 1:
        why = "Only one source"
    else:
        why = f'{n} independent sources disagree, from "{WAIT[int(min(r[0] for r in spans))]}" to "{WAIT[int(max(r[1] for r in spans))]}"'
    return {"text": wait_words(low, high), "level": (low + high) / 2, "sure": sure, "why": why}


def judge_group(found: list[tuple], slack: float, members: int, kind: str) -> tuple[list[tuple], bool, str]:
    """A group such as "tropical", from its plants. found holds (range or step, sure) for each plant that has one. It is well
    supported when most of them need nearly the same, they are at least half of the group, and several are well supported
    themselves. Returns what to show the middle of, whether that is well supported, and why."""
    spans = [f[0] for f in found]
    choices = largest_agreements(spans, slack)
    best, n = choices[0], len(found)
    k = len(best)
    one_answer = len({middle(c) for c in choices}) == 1
    if one_answer and well_supported(k, n) and 2 * k >= members and sum(sure for span, sure in found if span in best) >= SEVERAL:
        which = f"{k} of its {n} plants" if k < n else "Both of its plants" if k == 2 else f"All {k} of its plants"
        return best, True, f"{which} with {kind} need nearly the same"
    return spans, False, (f"The middle of {n}" if n > 1 else "From only one") + f" of its {members} plants on this list"


def says(source: dict) -> str:
    """The source's own figure in its own unit."""
    low, high = source["low"], source["high"]
    number = "" if low is None else f"{low:g}" if low == high else f"{low:g}\u2013{high:g}"
    return {"vwc_pct": number + "% water by volume",
            "container_capacity_pct": number + "% of what the pot holds",
            "tension_kpa": number + " kPa tension",
            "depletion_pct": number + "% of the available water used",
            "qualitative": wait_words(*source["wait"]) if source.get("wait") else "no watering point given"}[source["metric"]] + (" (field)" if source["setting"] == "field" else "")


def check_intervals(records, keys, sources):
    """A day range must be stated independently of any soil or probe reading."""
    by_id = {source["id"]: source for source in sources}
    checks = {}
    for row in records:
        days = row["days"]
        if len(days) != 2 or not all(type(d) is int for d in days) or not 1 <= days[0] <= days[1] <= 60:
            raise SystemExit(f"Invalid check interval for {row['plants']}")
        if "record" in row:
            source = by_id.get(row["record"])
            if not source or not set(row["plants"]) <= set(source["plants"]):
                raise SystemExit(f"Check interval cites the wrong plant or unknown record: {row['record']}")
            who, url = f"{source['authors']} {source['year']}", source["url"]
        else:
            who, url = row["source"], row["url"]
        if not (who and url.startswith("https://") and row["scope"] and row["note"] and row["plants"]):
            raise SystemExit(f"Missing check interval evidence for {row['plants']}")
        for key in row["plants"]:
            if key not in keys or key in checks:
                raise SystemExit(f"Unknown or duplicate check interval for {key}")
            checks[key] = dict(days=days, scope=row["scope"], note=row["note"], source=who, url=url)
    return checks


def build() -> tuple[str, str, list[dict]]:
    plants = json.loads((DATA / "plants.json").read_text(encoding="utf-8"))
    sources = json.loads((DATA / "sources.json").read_text(encoding="utf-8"))
    keys = {p["key"] for p in plants}
    checks = check_intervals(json.loads((DATA / "check_days.json").read_text(encoding="utf-8")), keys, sources)
    lost = sorted({k for s in sources for k in s["plants"]} - keys)
    if lost:
        raise SystemExit(f"sources.json names plants that plants.json does not have: {', '.join(lost)}")
    seen: dict[str, str] = {}
    entries = []
    for plant in plants:
        for name in [plant["name"], plant.get("sci"), *plant.get("also", [])]:
            if name and seen.setdefault(name.lower(), plant["key"]) != plant["key"]:
                raise SystemExit(f'"{name}" is a name of both {seen[name.lower()]} and {plant["key"]}')
        own = [s for s in sources if plant["key"] in s["plants"]]
        if plant.get("amount") and not any(s["id"] == plant.get("amount_from") and s.get("amount") for s in own):
            raise SystemExit(f"{plant['key']}: amount_from must name one of its sources that states an amount")
        if not own and not plant.get("members"):
            raise SystemExit(f"{plant['key']} has no source")
        entry = {**plant, **judge(own), "words": judge_words(own), "sources": own}
        if entry["sure"] and entry["words"] and contradicts(entry["range"], entry["words"]["level"]):
            entry.update(sure=False, why=f"{entry['why']}, but growing guides say otherwise")
        entries.append(entry)
    for group in [e for e in entries if e.get("members")]:
        members = [e for e in entries if e["key"] in group["members"]]
        if len(members) != len(group["members"]):
            raise SystemExit(f"{group['key']} has a member that is not on the list")
        found = [(m["range"], m["sure"]) for m in members if m["range"]]
        if found:
            agree, sure, why = judge_group(found, AGREE_WITHIN, len(members), "a range")
            group.update(range=tuple(to5(v) for v in middle(agree)), sure=sure, why=why)
        said = [((m["words"]["level"],) * 2, m["words"]["sure"]) for m in members if m["words"]]
        if said:
            agree, sure, why = judge_group(said, NEAR_WORDS, len(members), "advice")
            level = math.floor(2 * middle(agree)[0] + 0.5) / 2
            group["words"] = {"text": wait_words(level, level), "level": level, "sure": sure, "why": why}
        group["kinds"] = [m["name"] for m in members]
    page, rows = [], []
    for e in entries:
        item = {"name": e["name"], "sci": e.get("sci", ""), "also": e.get("also", [])}
        if e.get("genus"):
            item["genus"] = e["genus"]
        if e.get("kinds"):
            item["kinds"] = e["kinds"]
        if e["key"] in checks:
            item["check"] = checks[e["key"]]
        if e["words"]:
            item["guides"] = {key: e["words"][key] for key in ("text", "sure", "why")}
        for key in ("note", "amount"):
            if e.get(key):
                item[key] = e[key]
        # Keep experimental moisture numbers in the research table only.
        item["from"] = [[f"{s['authors'].split(',')[0].split(';')[0].strip()} {s['year']}", wait_words(*s["wait"])]
                        for s in e["sources"] if s.get("wait")]
        page.append(item)
        rows.append((e, item))
    script = ("// GENERATED by DisplayCenter/scripts/build_plant_types.py from data/plant_moisture. Do not edit.\n"
              "// check: days until a soil check. from: sources for advice in words. Trial measurements stay in PLANT_LIST.md.\n"
              "const plantTypes = [\n" + "".join("  " + json.dumps(i, ensure_ascii=False, separators=(",", ":")) + ",\n" for i in page) + "];\n")
    return script, table(rows), page


def table(rows: list) -> str:
    out = ["# When to water, by plant type", "",
           "GENERATED by `DisplayCenter/scripts/build_plant_types.py` from `plants.json` and `sources.json`. Do not edit. How the numbers are made:",
           "[README.md](README.md).", "",
           "| Plant | Trial moisture (% of full soak) | Soil check after watering | Trial confidence | What growing guides say | Confidence |",
           "| --- | --- | --- | --- | --- | --- |"]
    label = lambda sure, why: f"**Well supported.** {why}" if sure else f"Uncertain. {why}"
    # span: "20–30 %", or "20 %" when both ends are the same
    span = lambda r: "" if not r else f"{r[0]}\u2013{r[1]} %" if r[0] != r[1] else f"{r[0]} %"
    for e, item in rows:
        guides = item.get("guides")
        check = item.get("check")
        timing = ""
        if check:
            low, high = check["days"]
            days = str(low) if low == high else f"{low}\u2013{high}"
            timing = f"[{days} days]({check['url']}) ({check['scope']}). {check['note']}"
        out.append(f"| {e['name']} | {span(e['range']) or 'No measured range'} | {timing} | "
                   f"{label(e['sure'], e['why']) if e['range'] else ''} | {guides['text'].capitalize() if guides else ''} | "
                   f"{label(guides['sure'], guides['why']) if guides else ''} |")
    out += ["", "## Sources by plant", ""]
    for e, item in rows:
        if not e["sources"]:
            continue
        out += [f"### {e['name']}" + (f" (*{e['sci']}*)" if e.get("sci") else ""), ""]
        if e.get("note"):
            out.append(f"Also shown: {e['note']}\n")
        if e.get("amount"):
            by = next(s for s in e["sources"] if s["id"] == e["amount_from"])
            out.append(f"How much, shown: {e['amount']} From {by['authors'].split(',')[0]} {by['year']}: {by['amount'].rstrip('.')}.\n")
        for s in e["sources"]:
            found = soak_range(s)
            scale = f" = {span([to5(v) for v in found])} of a full soak" if found else ""
            why_not = f" Not used for the range: {s['leave_out']}." if s.get("leave_out") else ""
            out.append(f"- [{s['title']}]({s['url']}), {s['authors']}, {s['year']} ({CREDIBLE[s['source_type']]}; {s['group']}). "
                       f"**{says(s)}**{scale}. {s['finding']}{why_not}")
        out.append("")
    return "\n".join(out).rstrip() + "\n"


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--check", action="store_true", help="exit 1 if a generated file is out of date; write nothing")
    args = ap.parse_args()
    script, listing, page = build()
    outputs = {SCRIPT: script, TABLE: listing}
    stale = [p for p, text in outputs.items() if not p.exists() or p.read_text(encoding="utf-8") != text]
    size = (f"{len(page)} plant types: {sum('check' in i for i in page)} with a soil check interval, "
            f"{sum('guides' in i for i in page)} with advice in words ({sum(i['guides']['sure'] for i in page if 'guides' in i)} well supported)")
    if not stale:
        print(f"plant list up to date ({size})")
        return 0
    names = " and ".join(p.name for p in stale)
    if args.check:
        print(f"{names} out of date: run DisplayCenter/scripts/build_plant_types.py", file=sys.stderr)
        return 1
    for path in stale:
        path.write_text(outputs[path], encoding="utf-8", newline="\n")
    print(f"wrote {names} ({size})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
