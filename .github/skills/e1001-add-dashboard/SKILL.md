---
name: e1001-add-dashboard
description: >-
  Add, remove, enable, disable, or redesign a dashboard page on the reTerminal E1001
  firmware in this repository. Use for "new dashboard", "add a weather/calendar/... page",
  "remove dashboard", "turn off a dashboard", or changing what a dashboard shows.
---

# Add or change an E1001 dashboard

The contract is in `DESIGN.md` ("Dashboard contract"). If `src/dashboards/registry.cpp`
does not exist yet, phase 1 of the roadmap is not implemented: say so and implement or
propose phase 1 first instead of inventing another structure.

## Enable, disable, reorder

Configuration only; no code. Edit `config/device.json` (git-ignored; never print or commit
its secrets) and mirror structural changes in `config/device.example.json`. The order of
`dashboards` is the Left/Right order. Rebuild with `.\tools\build.ps1 Firmware` so the
config image is regenerated.

## Add a dashboard

1. Pick a stable lower-case `id` (it names the folder, the config key, and the cache file).
2. Create `src/dashboards/<id>/` modelled on the closest existing dashboard
   (`clock` needs no network; `weather` fetches JSON):
   - `model.hpp`: `struct Model` with fixed-size fields only (char arrays, integers,
     fixed arrays), at most 4 KiB, and `kSchemaVersion`. Bump the version whenever the
     layout changes, so old caches are discarded.
   - `view.cpp`: draw only inside the canvas you are given, using `ui/` components (cards,
     icons, value styles) and the rules in `.github/instructions/ui.instructions.md`. No
     Arduino headers, no I/O, no clock reads (use the `ViewContext` time).
   - `source.cpp`: fetch through `hal::Net` only; validate every field; return a
     `FetchStatus` for every failure instead of partially filling the model. Read settings
     from the `core::Settings` you receive, never from globals. Omit network work and set
     `needs_network = false` if the data is local.
   - `sample.cpp`: realistic sample models, including long text, so the preview shows
     worst-case layouts.
3. Add one line to `src/dashboards/registry.cpp`.
4. Add an entry to `config/device.example.json` (and your `config/device.json`), with
   its `settings` and an optional `schedule` override.
5. API keys or tokens go in `settings` in `config/device.json` only.

## Remove a dashboard

Delete its folder, its registry line, and its entries in both config files. Search for the
id string in `test/`, `docs/`, and `tools/` too.

## Verify

1. `.\tools\build.ps1 Preview`, then look at `out\preview\<id>-*.png` for every state
   (`ok`, `stale`, `error`, `low_battery`): no clipped text, aligned grid, icons paired
   with labels, readable at arm's length.
2. `.\tools\build.ps1 Firmware` must succeed.
3. Run the `e1001-reviewer` agent on the change.
4. Tell the user what to check on the device: real data, fetch time, and how the page looks
   after partial refreshes.
