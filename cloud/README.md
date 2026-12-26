# Cloud: database and dashboard

The backend every receiver uploads to, and the phone dashboard that reads from it. Supabase holds
the history, calibration and receiver accounts behind row-level security; Netlify hosts the
dashboard.

| | |
| --- | --- |
| **Database** | [`supabase/migrations/`](supabase/migrations/): every schema change, in order |
| **Edge functions** | [`supabase/functions/`](supabase/functions/): receiver uploads and the "water now" region (`receiver-snapshot`), receiver sign-up and claiming, the dashboard API |
| **Dashboard** | [`web/plant-dashboard/`](web/plant-dashboard/), live at [msv2-plants.netlify.app](https://msv2-plants.netlify.app) |
| **Tools** | [`scripts/`](scripts/): history export and live checks · [`tests/`](tests/) · [`research/`](research/): replays of the moisture calibration |
| **Write-ups** | [`docs/`](docs/) |

Both dashboard pages are generated, not hand-written: **Plants** (`index.html`) uses the cards of the
receiver page's own Status tab and **History** (`history.html`) is its History tab.
[`scripts/build_dashboard_history.mjs`](scripts/build_dashboard_history.mjs) builds both from the receiver page's
[source files](../DisplayCenter/ui/phone_page/README.md). What only
the hosted app needs, such as connecting a phone, is in [`scripts/dashboard_history/`](scripts/dashboard_history/).
After changing either, re-run that script (`--check` says whether it is needed). Every Netlify deploy uses
monthly credits, so test locally and deploy only when the maintainer asks for it:
`netlify deploy --prod` from the repo root.

Start with:
[Supabase setup](docs/SUPABASE_SETUP.md) ·
[how the moisture percent is made](docs/MOISTURE_PERCENT_RANGE_AND_FERTILIZER_2026-10-11.md)
