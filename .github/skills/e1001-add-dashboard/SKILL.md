---
name: e1001-add-dashboard
description: >-
  Add, remove, enable, disable, or redesign a dashboard page on the reTerminal E1001
  firmware in this repository. Use for "new dashboard", "add a weather/calendar/... page",
  "remove dashboard", "turn off a dashboard", or changing what a dashboard shows.
---

# Add or change an E1001 dashboard

The contract is in `DESIGN.md` ("Dashboard contract") and `src/core/dashboard.hpp`. Check
the roadmap status there: until phase 2 there is no configuration, so a dashboard is
shown when it is in the registry; data sources (`parse`, `direct`, `local`) arrive in
phases 4-5. Do not invent another structure for a phase that is not implemented yet;
propose the phase.

## Enable, disable, reorder

Configuration only; no code (from phase 2; before that, edit `kAll` in the registry). Edit `config/device.json` (git-ignored; never print or commit
its secrets) and mirror structural changes in `config/device.example.json`. The order of
`dashboards` is the Left/Right order. Rebuild with `.\tools\build.ps1 Firmware` so the
config image is regenerated.

## Add a dashboard

1. Pick a stable lower-case `id` (it names the folder, the config key, and the cache file).
2. Create `src/dashboards/<id>/` modelled on the closest existing dashboard
   (`clock` is local-only; `weather` supports both a direct API and the server):
   - `model.hpp`: `struct Model` with fixed-size fields only (char arrays, integers,
     fixed arrays), at most 4 KiB, and `static constexpr std::uint16_t kSchemaVersion`.
     Bump the version whenever the layout changes, so old caches are discarded and the
     server sees the new version. Declare the dashboard's functions (`draw`, `sample`)
     here, in namespace `dashboards::<id>`.
   - `view.cpp`: draw only inside the canvas you are given, using `ui/` components (cards,
     icons, value styles) and the rules in `.github/instructions/ui.instructions.md`. No
     Arduino headers, no I/O, no clock reads (use the `ViewContext` time).
   - Choose the data source(s) ("Data sources" in `DESIGN.md`). Ask the user if unclear:
     direct suits small public APIs without OAuth; server suits OAuth, private
     credentials, merged services, or heavy processing.
     - Direct: `direct.cpp` with `fetch_direct`, using `hal::Net` only, and the source
       name added to `direct_sources`.
     - Server: `parse.cpp` (portable, validates the `data` object field by field) and
       `server.schema.json` describing that object; add a unit test for `parse` with
       valid, missing-field, and wrong-type payloads, and a sample payload for
       `tools/sample-server.py`.
     - Local data only: `local`, and no network functions.
     In every path return a `FetchStatus` for every failure instead of partially filling
     the model, and read settings from the `core::Settings` you receive, never globals.
   - `sample.cpp`: realistic sample models, including long text, so the preview shows
     worst-case layouts. The device demo mode shows them too until real data exists.
   - `dashboard.cpp`: `extern const core::DashboardOps kDashboard =
     core::make_ops<Model, draw, sample>("<id>", "<Title>", <16 px icon>);`
3. In `src/dashboards/registry.cpp`, declare `dashboards::<id>::kDashboard` and add it
   to `kAll`.
4. Add an entry to `config/device.example.json` (and your `config/device.json`), with
   its `settings` (including `source`) and an optional `schedule` override.
5. API keys or tokens go in `settings` (direct) or `server.token` in `config/device.json`
   only.

## Remove a dashboard

Delete its folder, its declaration and `kAll` entry in the registry, and its entries in both config files. Search for the
id string in `test/`, `docs/`, and `tools/` too.

## Verify

1. `.\tools\build.ps1 Preview`, then look at `out\preview\<id>-*.png` for every state
   (`ok`, `stale`, `failed`, `error`, `low_battery`): no clipped text, aligned grid, icons paired
   with labels, readable at arm's length.
2. `.\tools\build.ps1 Firmware` must succeed.
3. Run the `e1001-reviewer` agent on the change.
4. Tell the user what to check on the device: real data, fetch time, and how the page looks
   after partial refreshes.
