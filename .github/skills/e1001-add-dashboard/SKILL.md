---
name: e1001-add-dashboard
description: >-
  Add, remove, enable, disable, or redesign a dashboard page on the reTerminal E1001
  firmware in this repository. Use for "new dashboard", "add a weather/calendar/... page",
  "remove dashboard", "turn off a dashboard", or changing what a dashboard shows.
---

# Add or change an E1001 dashboard

Read `DESIGN.md` ("Dashboard contract", "Current code") and `src/core/dashboard.hpp`.
Both the demo firmware and preview render sample data from `DashboardOps::sample`.
Config parsing, scheduling, and the standalone Open-Meteo client exist, but the demo
does not load config, fetch live data, or sleep between updates. Check the roadmap
before depending on a planned capability.

## Enable, disable, reorder

Today, `kAll` in `src/dashboards/registry.cpp` determines which dashboards are shown
and their Left/Right order. There is no runtime enable/disable toggle; changing the
registry changes what's shown in both the demo and preview. Keep at least one dashboard
registered: the demo displays the first entry at startup. Keep compiled IDs aligned
with `config/device.example.json` because the portable parser rejects unknown IDs.
Once firmware config integration lands, use `dashboards[].enabled` and array order.
`config/device.json` is git-ignored and can contain secrets; never print or commit it.

## Add a dashboard

1. Pick a stable lower-case `id` (it names the folder, the config key, and the cache file).
2. Create `src/dashboards/<id>/` modelled on the `clock` or `weather` sample renderer:
   - `model.hpp`: `struct Model` with fixed-size fields only (char arrays, integers,
     fixed arrays), at most 4 KiB, and `static constexpr std::uint16_t kSchemaVersion`.
     Bump the version when the model layout changes; the planned cache and server
     contract use it to detect incompatible data. Declare `draw` and `sample` here in
     namespace `dashboards::<id>`.
   - `view.cpp`: draw only inside the canvas you are given, using `ui/` components (cards,
     icons, value styles) and the rules in `.github/instructions/ui.instructions.md`. No
     Arduino headers, no I/O, no clock reads (use the `ViewContext` time).
   - `sample.cpp`: realistic sample models, including long text, so the preview shows
     worst-case layouts. The device demo uses the same samples.
   - `dashboard.cpp`: `extern const core::DashboardOps kDashboard =
     core::make_ops<Model, draw, sample>("<id>", "<Title>", <16 px icon>);`
3. In `src/dashboards/registry.cpp`, declare `dashboards::<id>::kDashboard` and add it
   to `kAll`.
4. Add an entry with the `id` and `enabled` to `config/device.example.json`, plus any
   relevant non-secret settings or schedule override. Mirror structural changes in the
   ignored config only if the task includes updating local configuration.

## Data sources

- For existing weather retrieval, follow `open_meteo.hpp` and `src/hal/weather_https.hpp`:
  portable parsing and bounded requests, with ESP32 HTTPS behind an injected transport.
  This client is not called by the demo.
- For a new live source, follow the implemented parts of the contract and discuss missing
  roadmap work before wiring it into the framework. Direct suits small public APIs without
  OAuth; server suits private credentials, OAuth, or merged/heavy data; local needs no
  network. Keep the view independent of every source.
- The generic `fetch_direct`, `parse`, and `local` hooks, server schemas, and
  `tools/sample-server.py` are planned, not present. When implementing them, validate
  payloads before publishing results and report failures without exposing secrets. Real
  API keys or tokens belong only in the ignored configuration.

## Remove a dashboard

Delete its folder, its declaration and `kAll` entry in the registry, and its entry in the
tracked config example. Flag any matching local config entry for removal; the parser rejects
unknown IDs. Search for references in `test/`, `docs/`, and `tools/`.

## Verify

1. `.\tools\build.ps1 Preview`, then look at `out\preview\<id>-*.png` for every state
   (`ok`, `stale`, `failed`, `error`, `low_battery`): no clipped text, aligned grid, icons paired
   with labels, readable at arm's length.
2. `.\tools\build.ps1 Firmware` must succeed. For data or config changes, run the
   relevant existing native tests using `e1001-dev-loop`. When a dashboard adds a
   `parse.cpp`, cover valid and invalid payloads with basic native Unity tests.
   Beyond that baseline, add tests only for major behavior per `AGENTS.md`.
   Layout changes and dashboards without a parser do not need their own test suite.
3. Use the `e1001-reviewer` checks and report hardware-only checks that apply to the
   change (for example, display orientation and refresh quality for visual changes).
