---
name: e1001-add-dashboard
description: >-
  Add, remove, enable, disable, or redesign a dashboard page on the reTerminal E1001
  firmware in this repository. Use for "new dashboard", "add a weather/calendar/... page",
  "remove dashboard", "turn off a dashboard", or changing what a dashboard shows.
---

# Add or change an E1001 dashboard

The contract is in `DESIGN.md` ("Dashboard contract") and `src/core/dashboard.hpp`. Check
the roadmap status there: configuration decides which dashboards are shown; the direct
data source (`fetch_direct`) and the on-board SHT4x hook (`update_sht4x`) are implemented,
while `parse` (server) arrives in a later phase. Do not invent another structure for a phase that is not
implemented yet; propose the phase.

## Enable, disable, reorder

Configuration only; no code. Edit `config/device.json` (git-ignored; never print or commit
its secrets) and mirror structural changes in `config/device.example.json`. The order of
`dashboards` is the Left/Right order. Rebuild with `.\tools\build.ps1 Firmware` so the
config image is regenerated. Config IDs must match dashboards compiled into `kAll` in
`src/dashboards/registry.cpp`; the parser rejects unknown IDs.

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
     Arduino headers, no I/O, no clock reads (use `ViewContext::device.time`).
   - Choose the data source(s) ("Data sources" in `DESIGN.md`). Ask the user if unclear:
     direct suits small public APIs without OAuth; server suits OAuth, private
     credentials, merged services, or heavy processing.
     - Direct: portable `direct.cpp` with `fetch_direct(const char* settings_json,
       const core::HttpTransport&, Model&)`, registered with `core::make_direct_ops`
       and its source name; unit-test it with a mock transport (see
       `test/test_weather_direct`).
     - Server: `parse.cpp` (portable, validates the `data` object field by field) and
       `server.schema.json` describing that object; add a unit test for `parse` with
       valid, missing-field, and wrong-type payloads, and a sample payload for
       `tools/sample-server.py`.
     - Local SHT4x data: read `ViewContext::device.indoor`. Only Clock schedules
       measurement and persists the reading; additional dashboards do not register
       their own sensor callback. Local-only dashboards use `make_ops`.
     In every path return a `FetchStatus` for every failure instead of partially filling
     the model, and read settings from the `settings_json` you receive, never globals.
   - `sample.cpp`: realistic sample models, including long text, so the preview shows
     worst-case layouts. Local dashboards without a sensor yet also show them on the device.
   - `dashboard.cpp`: `extern const core::DashboardOps kDashboard =
     core::make_ops<Model, draw, sample>("<id>", "<Title>", <16 px icon>);`
3. In `src/dashboards/registry.cpp`, declare `dashboards::<id>::kDashboard` and add it
   to `kAll`.
4. Add an entry with the `id` and `enabled` to `config/device.example.json`, plus any
   relevant non-secret settings or schedule override. Mirror structural changes in the
   ignored config only if the task includes updating local configuration.

## Data sources

- For direct retrieval, follow the weather dashboard: `open_meteo.hpp` and `direct.cpp`
  do portable parsing and bounded requests, with ESP32 HTTPS (`src/hal/https.hpp`) behind
  an injected `core::HttpTransport`. The firmware calls `fetch_direct` on schedule.
- For on-board sensor data, follow the clock dashboard (`sensor.cpp`, `src/hal/sht4x.hpp`).
- For a new live source, follow the implemented parts of the contract and discuss missing
  roadmap work before wiring it into the framework. Direct suits small public APIs without
  OAuth; server suits private credentials, OAuth, or merged/heavy data; local needs no
  network. Keep the view independent of every source.
- The server `parse` hook, server schemas, and `tools/sample-server.py` are planned, not
  present. When implementing them, validate payloads before publishing results and report
  failures without exposing secrets. Real API keys or tokens belong only in the ignored
  configuration.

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
