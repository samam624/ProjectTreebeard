# MSV4 research scripts

Experiments, replays and figure scripts. No probe, receiver or release needs anything in here. Tools for a real
probe are in [`scripts/`](../scripts/), and checks that can fail are in [`tests/`](../tests/).

Run every script from the repository root, for example:

```text
python MSV4/research/moisture/msv4_moisture_plot.py
```

Most read the histories in `data/sensor_logs/cache/`. Refresh them first with
`cloud/scripts/fetch_supabase_history.py --raw --cache`; see [the sensor log guide](../../data/sensor_logs/README.md).

| Folder | What is in it | Start with |
| --- | --- | --- |
| [`common/`](common/) | Modules that several folders import: reading decoder, weighings, watering model and rule | `msv4_experimental_moisture.py`, `msv4_watering_model.py` |
| [`moisture/`](moisture/) | Readings against the scale and against temperature | `msv4_moisture_plot.py` |
| [`watering/`](watering/) | Past watering rules, replayed on recorded data | `msv4_drying_rate_plot.py` |
| [`impedance/`](impedance/) | Sweeps, electrode models, noise | `msv4_cloud_sweeps.py` |
| [`power/`](power/) | Calculated power use. No supply current has been measured | `msv4_power_budget.py` |
| [`radio/`](radio/) | Signal level against readings received, and longer-range radios compared | `msv4_range_options.py` |
| [`figures/`](figures/) | Drawings for slides and write-ups | |

`common/msv4_slope_rule.py` and `common/msv4_watering_model.py` are the reference copies of the cloud's `slope.ts` and
`water-balance.ts`. Their `--export-parity` writes the fixtures that the cloud tests compare against.

## Adding a script

- Put it in the folder for its subject. If a second folder needs to import it, move the shared part to `common/`.
- A script reaches the shared modules with this line before the imports:

  ```python
  sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "common"))
  ```

- `scripts/`, firmware, cloud and receiver code never import from here.

Until 2026-12-25 all of these were in `MSV4/scripts/`. Saved outputs and older commits still name that path; the file names
did not change.
