# When to water, from published research

What growers, researchers and gardens have written about how dry the soil should get before a plant is watered. The receiver's phone
page looks a plant type up here and shows the answer beside the probe's reading. It is advice only: it does not change a reminder.

| File | What it is |
| --- | --- |
| `sources.json` | One record per source and plant: what was tested, the number or advice, where in the source it stands, and the link |
| `plants.json` | The plants and plant groups the page knows, with their other names |
| [PLANT_LIST.md](PLANT_LIST.md) | The result, with every source. Generated, do not edit |

After a change to either JSON file:

```powershell
python DisplayCenter/scripts/build_plant_types.py          # this folder's list, and the one the page uses
python DisplayCenter/scripts/build_phone_page.py           # the receiver's page
node cloud/scripts/build_dashboard_history.mjs             # the hosted page
```

GitHub runs all three with `--check`.

## What is in it (2026-12-30)

462 records from 181 separate labs and institutions, for 119 plants and 14 groups such as "tropical":

| | Entries | Well supported |
| --- | --- | --- |
| A measured range for pots | 65 | 4 |
| Advice in words ("water when the top inch feels dry") | 79 | 57 |
| Neither: the research measured something a probe cannot show | 15 | |

**Few measured ranges are well supported**, because few plants were tested twice. Of the 54 plants with a range, 43 have a single lab
behind it. For the other 11, the labs agree on basil, petunia, annual vinca and scarlet sage. They disagree on six, and on aloe vera they
agree with each other but not with the growing guides. The guides agree with each other far more often.

## How a number is made

1. **Only the moisture at which a plant was watered counts.** Many trials top pots up to a level every day instead. That level says how
   wet the pot was kept, not how dry it may get, so those records have a `leave_out` reason and no say in the range.
2. **Everything is put on one scale: percent of a full soak**, the water in a pot against what it holds once a soaking has drained
   (container capacity). A source that gives water by volume is divided by the capacity it reports itself, or by 55 % if it reports none.
   55 % is the middle of the 45 to 65 % that Bilderback et al. 2005 (HortTechnology 15:747) give for commercial potting mixes. Soil
   tension, "percent of available water used" and field soil are kept in the file but not converted. That would be a guess.
3. **One lab or institution is one voice**, however many papers it wrote.
4. The range is everything the agreeing voices cover, from the lowest to the highest. If they do not agree, it is everything all of them
   cover. A middle would be a number none of them gave.
5. All ranges are rounded to 5 points.

### Words

Advice in words is put on five steps, in `wait` as the lowest and highest step the text allows:

| Step | Meaning |
| --- | --- |
| 0 | Keep the soil wet at all times |
| 1 | Keep it evenly moist |
| 2 | Water when the top inch or two feels dry |
| 3 | Water when it is nearly dry all the way through |
| 4 | Let it dry out completely |

"Never let it dry out completely" is `[1, 3]`. Trials that only compare watering intervals, such as daily against weekly, get no `wait`.

### The label

**Well supported** needs all of these:

- **Two independent sources or more agree.** Numbers agree when their ranges, each widened by 5 points, share a point. Words agree when
  they allow the same step, or steps next to each other: "keep it evenly moist" and "water when the top inch feels dry" are nearly the
  same advice, and the card then says what lies between them
- **They are at least two thirds** of all independent sources with a comparable statement
- **There is one answer.** If one source could side with either of two others that disagree, nothing is settled
- **For a measured range, the growing guides do not say the opposite.** Aloe vera is the case: two labs grew it for its gel and watered at
  60 to 75 % of a full soak, while the guide lets it dry out

Everything else is **Uncertain**, and Setup says why.

A group such as "tropical" shows the middle of its plants. It is well supported when at least two thirds of its plants with advice need
nearly the same, they are at least half of the group, and two or more of them are well supported themselves.

The rule was three sources and three quarters until it was tried on the data on 2026-12-30: 19 pieces of advice and no range passed.
Widening the 5 points was tried too and left out. Nothing changes up to 9 points, and at 10 strawberry's 35 to 80 % would count as agreement.

### On the probe's own scale

A card shows "water left", which is not the same as percent of a full soak. An MSV4 probe's scale was compared with the weight of one
pot from 2026-12-14 to 12-30:

```text
water left = 100 - 100 * k * ln(100 / soak) / 4.25        k = 1.37 to 2.22
```

The two values of `k` are for no water and for 125 g of water in the 835 g of soil that was weighed as dry. Nobody has measured which is
right, so the page shows the range both allow, and says "about". **Drying that pot out fully and weighing it would settle it.** One pot,
one soil mix and three probes stand behind this. MSV2 and MSV3 probes learn another scale, so their cards name the range in percent of a
full soak and do not mark it on the bar.

## What these numbers cannot tell

- **They lean wet for a home.** Trials look for the most growth, mostly in a bright, warm greenhouse. That is not the driest a plant
  puts up with. Alocasia grew best at 40 % water by volume or more, and its leaves were still healthy at 25 % (Hsieh and Yeh 2025).
- **They lean wet for a pot that is soaked each time.** Many trials hold the soil just above the watering point and never soak it.
  Tomato and pepper plants that were soaked at every watering differed little between 15 and 60 % (Fidler and Gómez 2025).
- **The ranges are far wetter than the 10 % line** the receiver warns at. The two answer different questions: where growth is best, and
  when this pot is nearly used up.
- Eight ranges, pothos and peace lily among them, come from trials of watering intervals with three pots each (Kwon et al. 2015, 2017).
- The aloe trials were run for leaf and gel yield. Growing guides let aloe dry out much further.
- 119 records were read as an abstract only (`access`).

## Not read

Some publishers' pages refuse automated reading or sit behind a payment, and were left alone. The ones most likely to add a number:

- pothos (2026) and poinsettia kept indoors (2026), on ScienceDirect
- *Agave weberi* at four moisture levels (Bergsten 2013)

## Adding a source or a plant

Add a record to `sources.json`, one line, with the fields of its neighbors:

| Field | What it holds |
| --- | --- |
| `plants` | Keys from `plants.json` |
| `metric`, `low`, `high` | `vwc_pct`, `container_capacity_pct`, `tension_kpa`, `depletion_pct` or `qualitative`, and the range the source found best. No number: `null` |
| `capacity_vwc_pct` | What the mix held at container capacity, if the source says so |
| `wait` | The steps above, only for advice on when to water |
| `leave_out` | Why a number has no say in the range |
| `group` | The lab or institution. Two papers from one lab share it, or they count twice |
| `where` | The table, section or page. Do not copy the source's text into this file |
| `amount` | How much to water, if the source says so |

A new plant needs an entry in `plants.json` and at least one source. The build stops if a name is used twice, a key is unknown, or a plant
has no source.
