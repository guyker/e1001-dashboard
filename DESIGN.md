# Design

Status: **target design, approved; not implemented yet.** Today one hard-coded page
renders once at boot (see "Current code" at the end). Implement in the phases listed under
"Roadmap"; update each section's status as it lands.

## Goals and invariants

1. Several dashboards; Left and Right switch between the enabled ones, in configured order.
2. Each wake does one job, updates the panel, and returns to deep sleep. Every path,
   including errors and timeouts, ends asleep with the panel hibernated.
3. Dashboards are isolated: one failing, slow, or removed dashboard never affects the
   others, the top bar, or the sleep cycle.
4. Adding, removing, enabling, or disabling a dashboard is a local change: a folder plus one
   registry line in code, or one `enabled` flag in the configuration.
5. The Windows preview renders the same pixels as the device for every dashboard and state.

## Structure

```text
src/
  app/               device only: wake cycle, button handling, sleep          (Arduino)
  hal/               device only: panel, buttons, battery, RTC, Wi-Fi, HTTP,
                     storage, time                                           (Arduino)
  core/              portable: config model + parser, scheduler, app state,
                     dashboard interface, registry                           (no Arduino)
  ui/                portable: canvas, layout grid, top bar, cards, icons,
                     standard states (stale, error, empty)                   (no Arduino)
  dashboards/
    registry.cpp     the one list of compiled-in dashboards
    clock/           model.hpp  view.cpp  source.cpp  sample.cpp
    weather/         model.hpp  view.cpp  source.cpp  sample.cpp
  firmware.cpp       device entry point -> app::run()
  preview.cpp        Windows entry point -> renders every dashboard x state
test/                Unity tests for core/ (native environment)
config/
  device.example.json   tracked template
  device.json           your real configuration and secrets (git-ignored)
```

Build environments: `e1001` compiles everything except `preview.cpp` and the `sample.cpp`
files; "Preview" lists what `preview` compiles. `core/` and `ui/` compile in both, so they
include no Arduino, ESP-IDF, or network headers (`hal::Net` is only forward-declared there).

## Dashboard contract

Each dashboard is a folder with four parts and a namespace of its own:

| File | Builds for | Responsibility |
|---|---|---|
| `model.hpp` | both | `struct Model`: fixed-size, trivially copyable data shown on screen (no pointers, no `String`), plus `kSchemaVersion` |
| `view.cpp` | both | `draw(const Model&, ui::Canvas&, const ui::ViewContext&)`; pure drawing |
| `source.cpp` | device | `fetch(const core::Settings& settings, hal::Net&, Model& out) -> FetchStatus` |
| `sample.cpp` | preview | sample `Model` values for the preview |

The registry adapts each folder to one interface:

```cpp
namespace core {
enum class FetchStatus : uint8_t { ok, no_network, timeout, http_error, parse_error, bad_settings };

struct DashboardInfo {
  const char* id;        // stable key used in config and cache files, e.g. "weather"
  const char* title;     // shown in the top bar
  uint16_t icon;         // Open Iconic glyph
  size_t model_size;     // <= kMaxModelBytes (4 KiB)
  uint16_t schema_version;
  bool needs_network;    // false -> never wakes Wi-Fi (e.g. clock)
};

struct DashboardOps {    // function table; no virtual dispatch or heap needed
  DashboardInfo info;
  FetchStatus (*fetch)(const Settings&, hal::Net&, void* model);         // device only
  void (*draw)(const void* model, ui::Canvas&, const ui::ViewContext&);
};
}
```

Isolation rules enforced by the framework, not by each dashboard:

- **Drawing area.** `draw` receives a canvas clipped to the content area below the top bar;
  it cannot draw over the bar or outside its area.
- **Time budget.** `fetch` runs with a deadline (default 15 s); the HTTP wrapper enforces
  connect/read timeouts and a maximum body size. Dashboards never touch Wi-Fi, sleep, the
  panel, or buttons.
- **Data.** A dashboard writes only its own `Model` buffer. The framework stores it in its
  own cache file and discards it if the size or schema version does not match.
- **Failure.** On a fetch error the framework keeps the last good model and shows it with a
  stale badge; with no good model it draws a standard error card naming the dashboard and
  the `FetchStatus`. The sleep cycle continues normally.
- **Removal.** Deleting a folder and its registry line removes it; configuration entries
  with an unknown `id` are ignored with a warning on the status page.

## Configuration

One JSON document, `config/device.json` (git-ignored; template `config/device.example.json`).
The firmware build packs it into a LittleFS image for the `spiffs` partition
(`0x1910000`, 6.75 MiB) shipped as a separate file in the flashing ZIP, so it can be
re-flashed without rebuilding the app. A `config.json` on the microSD card, if present,
replaces the stored copy on the next boot (later phase).

```json
{
  "wifi": { "ssid": "home", "password": "..." },
  "time": { "tz": "IST-2IDT,M3.4.4/26,M10.5.0", "ntp": "pool.ntp.org" },
  "schedule": [
    { "from": "00:00", "to": "06:00", "every": 0 },
    { "from": "09:00", "to": "20:00", "every": 15 }
  ],
  "display": { "full_refresh_every": 10 },
  "dashboards": [
    { "id": "clock", "enabled": true },
    { "id": "weather", "enabled": true,
      "schedule": [ { "from": "06:00", "to": "22:00", "every": 30 } ],
      "settings": { "source": "open-meteo", "lat": 32.08, "lon": 34.78, "units": "metric" } }
  ]
}
```

- Order of `dashboards` is the switching order; `enabled: false` hides one.
- `settings` is passed only to that dashboard; its `source` selects a public API or
  `"server"` with a `url` returning JSON in the dashboard's own schema (hybrid data source).
- Validation happens once at load. Invalid configuration shows a setup screen listing the
  problems and sleeps until a button press; it never boot-loops.
- Secrets live only in `config/device.json` and the generated image, never in tracked files.

## Schedule

A schedule is a list of `[from, to)` windows in local time with `every` minutes.

- `every > 0`: update at `from`, `from + every`, ... while inside the window.
- `every = 0`, or a time outside every window: no scheduled updates.
- `to` earlier than `from` wraps past midnight; `"24:00"` is allowed as an end.
- Overlapping windows or `every` outside 0..1440 are configuration errors.
- **Scope:** the device `schedule` is the default; a dashboard's own `schedule` overrides it.
  Only the dashboard on screen is refreshed on schedule, so the next timer wake comes from
  the current dashboard's effective schedule.
- `core::next_update(now, schedule) -> optional<time>` is a pure function with unit tests
  (window edges, midnight wrap, DST changes, empty schedule).

## Wake cycle

```mermaid
stateDiagram-v2
  [*] --> Boot
  Boot --> LoadState: read wake cause, RTC state, config
  LoadState --> Setup: config invalid
  LoadState --> Act
  Act --> Render: Left/Right = switch, cached model
  Act --> Fetch: Timer (current), Refresh, PowerOn, or stale after switch
  Fetch --> Render
  Render --> Linger: after a switch
  Linger --> Act: another button within 3 s
  Linger --> Fetch: no press, current model older than its interval
  Linger --> Sleep: no press, model fresh
  Render --> Sleep
  Setup --> Sleep
  Sleep --> [*]: panel hibernated, timer = next_update, ext1 = buttons
```

- **Wake causes.** Power-on/reset, timer, or ext1 on GPIO3 (Refresh), GPIO4 (Right),
  GPIO5 (Left), all active low. The pressed button is read from the ext1 wake status.
  GPIO3 is a strapping pin: verify on hardware that holding Refresh at reset is harmless.
- **Switch.** Move to the next/previous enabled dashboard (wrapping), draw its cached
  model immediately with a partial refresh, wait up to 3 s for more presses, then fetch
  only if the model is older than that dashboard's current `every` (and `every > 0`).
- **Refresh press.** Fetch the current dashboard and do a full refresh. A long press
  (>= 2 s) shows the status page.
- **Persisted state.** RTC slow memory (survives deep sleep): current dashboard index,
  partial-refresh counter, last error, per-dashboard fetch time. LittleFS: cached models
  (`/cache/<id>.bin` with header `{schema_version, size, fetched_at, status}`). A cold boot
  restores the index from NVS and models from LittleFS.
- **Network on demand.** Wi-Fi connects only when a fetch needs it and is switched off
  before rendering. Each wake that connects also syncs NTP if the last sync is > 24 h old.
- **Time.** System time survives deep sleep. NTP sets it and the PCF8563 RTC; after a
  power loss without Wi-Fi, time is restored from the RTC. Local time uses the POSIX `tz`.

## Display and UI

- **Refresh policy.** Partial (fast) refresh for switches and scheduled updates; full
  refresh on Refresh, power-on, setup/status screens, and after `full_refresh_every`
  partial refreshes, to clear ghosting.
- **Top bar** (shared, 48 px): dashboard icon and title on the left; page dots (filled =
  current) in the centre; on the right "updated HH:MM", a stale/error icon when the model
  is old or the last fetch failed, Wi-Fi state of the last connection, battery icon with
  percentage. Drawn by `ui::draw_top_bar(const TopBarModel&)`; dashboards cannot change it.
- **Content area:** below the bar, 16 px outer margin, 8 px grid, cards with rounded
  corners. Fonts, icon sizes, and states follow `.github/instructions/ui.instructions.md`.
- **Battery.** Read once per wake (ADC GPIO1, enable GPIO21, divider x2). Below 15 %:
  warning icon and scheduled intervals doubled; below 5 %: "Please charge" screen and
  sleep until a button press.

## Preview

The `preview` environment compiles `core/`, `ui/`, every dashboard's `view.cpp` and
`sample.cpp`, and `preview.cpp`. It writes one PNG per dashboard and state
(`ok`, `stale`, `error`, `low_battery`) to `out/preview/` plus a contact sheet
`out/dashboard.png`. Unit tests for `core/` run with `pio test -e native`.

## Roadmap

| Phase | Scope | Verified by |
|---|---|---|
| 1 | Folder structure, dashboard contract, registry, top bar, UI kit, preview of all states | Preview PNGs |
| 2 | Configuration model and parser, scheduler, unit tests | `pio test -e native` |
| 3 | Wake cycle, buttons, deep sleep, RTC state, partial refresh, battery | Device |
| 4 | Wi-Fi, time sync, HTTP wrapper, cache, config image in the ZIP | Device |
| 5 | Clock and weather (Open-Meteo, no API key) dashboards | Preview + device |
| Later | Status page, microSD config import, OTA, buzzer/LED feedback | Device |

New dependency needed from phase 2: ArduinoJson 7 (MIT) for configuration and API parsing;
pin it in `platformio.ini`. LittleFS and the HTTPS certificate bundle come with
Arduino-ESP32.

## Current code

```text
dashboard::render(data, frame)      platform-independent, U8g2 drawing into an 800 x 480 1-bit frame
        |                                   |
src/firmware.cpp (ESP32-S3)          src/preview.cpp (Windows)
  writes frame to UC8179 panel         writes frame as PBM -> PNG
```

- **One renderer, two hosts.** `src/dashboard.cpp` uses only the C core of U8g2 and the
  standard library, so it compiles for the ESP32-S3 (`e1001`) and Windows (`preview`).
- **Frame contract.** `dashboard::Frame` is row-major, 100 bytes per row, MSB first, and
  `1 = black` (PBM convention). The UC8179 expects `0 = black`, so the firmware sends it
  inverted. Both hosts read this one buffer; never draw separately per host.
- **Firmware cycle.** Deselect the microSD card (it shares the SPI bus), initialise the
  panel on HSPI, render, full refresh, hibernate the panel. The ESP32 stays awake.
- **Build outputs.** A merged image (bootloader 0x0, partition table 0x8000, OTA data
  0xE000, app 0x10000) using the 32 MB `default_32MB.csv` layout, checked by
  `tools/verify-image.py` before packaging.
