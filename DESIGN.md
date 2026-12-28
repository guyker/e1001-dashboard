# Design

Status: **target design, approved; phase 1, portable phase-2 core, and the stage-1 live weather
firmware implemented** (structure, dashboard contract, registry, UI kit, top bar, preview, config
parser/model and scheduler, LittleFS config loading, Wi-Fi/NTP, direct Open-Meteo weather).
The firmware polls buttons while awake; the deep-sleep wake cycle, cache, and battery are not
implemented.
"Current code" at the end describes what runs today; the roadmap lists what is next.
Update each section's status as phases land.

## Goals and invariants

1. Several dashboards; Left and Right switch between the enabled ones, in configured order.
2. Each wake does one job, updates the panel, and returns to deep sleep. Every path,
   including errors and timeouts, ends asleep with the panel hibernated.
3. Dashboards are isolated: one failing, slow, or removed dashboard never affects the
   others, the top bar, or the sleep cycle.
4. Adding, removing, enabling, or disabling a dashboard is a local change: a folder plus its
   registry entry in code, or one `enabled` flag in the configuration.
5. The Windows preview renders the same pixels as the device for every dashboard and state.

## Structure

```text
src/
  app/               device only: wake cycle, button handling, sleep          (Arduino)
  hal/               device only: panel, buttons, battery, RTC, Wi-Fi, HTTP, SHT4x,
                     storage, time                                           (Arduino)
  core/              portable: dashboard contract, registry lookup, screen composition,
                     sample states, config parser/model and scheduler; later app state,
                     server envelope check                                   (no Arduino)
  ui/                portable: canvas, geometry, style tokens, icons, widgets (cards,
                     temperatures, battery, page dots), top bar, standard
                     states (error panel, charge screen), SHT4x decoder      (no Arduino)
  dashboards/
    registry.cpp     the one list of compiled-in dashboards
    clock/           model.hpp  view.cpp  sample.cpp  dashboard.cpp  sensor.cpp
    weather/         model.hpp  view.cpp  sample.cpp  dashboard.cpp  direct.cpp
                     open_meteo.*   later: parse.cpp  server.schema.json
  firmware.cpp       device entry point (stage 1: polling loop; phase 3: -> app::run())
  preview.cpp        Windows entry point -> renders every dashboard x state
test/                Unity tests for core/ and each dashboard's parse.cpp (native)
config/
  device.example.json   tracked template
  device.json           your real configuration and secrets (git-ignored)
tools/
  build.ps1          Firmware / Preview / CompileDb targets
  embed-weather.py   PlatformIO pre-build step: weather JSON to a C++ include
  preview-png.py     PBM -> PNG and the contact sheet
  verify-image.py    validates the merged firmware image before packaging
  sample-server.py   local reference server for the server data source (phase 5)
```

Build environments: `e1001` compiles everything except `preview.cpp`; `preview` compiles
everything except `firmware.cpp`, `app/`, and `hal/`. `-I src` is set for both, so includes
are rooted at `src/` (`#include "ui/canvas.hpp"`). `core/`, `ui/`, and dashboards
compile in both, so they include no Arduino, ESP-IDF, or network headers; network access goes
through the portable `core::HttpTransport` (`core/http.hpp`), which `hal/https` implements
on the device and tests mock (ArduinoJson is portable and allowed).

## Dashboard contract

Each dashboard is a folder with these parts and a namespace of its own:

| File | Builds for | Responsibility |
|---|---|---|
| `model.hpp` | both | `struct Model`: fixed-size, trivially copyable data shown on screen (no pointers, no `String`), plus `kSchemaVersion`; declares the dashboard's functions |
| `view.cpp` | both | `draw(const Model&, const ui::Canvas&, const ui::ViewContext&)`; pure drawing with `ui/` widgets |
| `sample.cpp` | both | `sample(Model&)`: realistic sample values, used by the preview and the device demo mode |
| `dashboard.cpp` | both | `extern const core::DashboardOps kDashboard = core::make_ops<Model, draw, sample>(id, title, icon)`, or `make_direct_ops<Model, draw, sample, fetch_direct>(id, title, icon, source)` |
| `parse.cpp` | both | (phase 4/5) `parse(JsonObjectConst data, Model& out) -> FetchStatus`: validates and maps the dashboard's own JSON payload; used for the server source and unit-tested on Windows. Omit for local-only dashboards |
| `direct.cpp` | both | `fetch_direct(const char* settings_json, const core::HttpTransport&, Model& out) -> FetchStatus`: calls a public API directly and maps it into the model, writing `out` only on success; unit-tested with a mock transport. Omit if the dashboard is server-only or local |
| `sensor.cpp` | both | (local SHT4x dashboards) `update_sht4x(const core::sht4x::Reading&, Model&) -> FetchStatus`: applies a verified on-board reading to the model without touching hardware |
| `server.schema.json` | docs | (phase 5) JSON Schema of the `data` object a server must return; required when `parse.cpp` exists |

The registry adapts each folder to one interface (`src/core/dashboard.hpp`):

```cpp
namespace core {
enum class FetchStatus : uint8_t {
  ok, no_network, timeout, http_error, parse_error, bad_settings, no_time, sensor_error };

struct DashboardInfo {
  const char* id;        // stable key used in config, cache files, and server URLs, e.g. "weather"
  const char* title;     // shown in the top bar
  ui::Icon icon;         // 16 px Open Iconic glyph for the top bar
  size_t model_size;     // <= kMaxModelBytes (4 KiB), checked at compile time by make_ops
  uint16_t schema_version;
  const char* direct_source;  // settings.source served by fetch_direct, e.g. "open-meteo"
};

struct DashboardOps {    // function table; no virtual dispatch or heap needed
  DashboardInfo info;
  void (*init_model)(void* storage);
  void (*draw)(const void* model, const ui::Canvas&, const ui::ViewContext&);
  void (*sample)(void* model);
  // nullptr when unsupported; writes the model only on ok:
  FetchStatus (*fetch_direct)(const char* settings_json, const HttpTransport&, void* model);
  FetchStatus (*update_sht4x)(const sht4x::Reading&, void* model);
  // phase 4/5:
  // FetchStatus (*parse)(JsonObjectConst data, void* model);
};
}
```

`core::make_ops<Model, draw, sample>()` builds the table from typed functions and checks
at compile time that `Model` is trivially copyable and fits the buffer's size and alignment.
Both hosts call `init_model` on aligned storage before any callback accesses it as a `Model`.
`core::make_sht4x_ops` adds the typed callback that applies a sensor reading.
`src/dashboards/registry.cpp` declares each `kDashboard` and lists it in `kAll`; that is
the only place that names dashboards.

A dashboard with neither `fetch_direct` nor `parse` does not wake Wi-Fi for data. The clock
may connect only when needed to obtain a valid system time; its SHT4x readings use I2C.

Isolation rules enforced by the framework, not by each dashboard:

- **Drawing area.** `draw` receives a canvas clipped to the content area below the top bar;
  it cannot draw over the bar or outside its area.
- **Time budget.** Each Open-Meteo client call has a 15 s budget; the weather dashboard
  makes separate current and daily calls. The HTTP wrapper bounds the caller's wait and caps
  body size. Dashboards never touch Wi-Fi, sleep, the panel, or buttons.
- **Data.** A dashboard writes only its own `Model` buffer. Stage 1 keeps it in RAM;
  persistent caching and size/schema checks on cache load are planned.
- **Local sensor.** The HAL reads and CRC-validates an SHT4x frame before calling the
  dashboard's update callback. The callback validates and applies the complete reading;
  sensor errors leave the last good model intact.
- **Failure.** On a fetch error the framework keeps the last drawable model and shows it with a
  Failed badge; Stale means a scheduled update is overdue. With no drawable model it draws a
  standard error card naming the dashboard and the `FetchStatus`.
- **Removal.** Deleting a folder and its registry line removes it; configuration entries
  with an unknown `id` are rejected, whether enabled or disabled.

## Data sources

### Open-Meteo direct retrieval

The weather client exposes three independent methods: `fetch_current` (15
fields), `fetch_daily` (22 fields, 1–16 days), and `fetch_hourly` (355 fields,
1–24 hours). The field lists are pinned to the published Forecast API OpenAPI
specification in `src/dashboards/weather/open_meteo_fields.inc`. Configuration
comes from the weather dashboard's `settings`: `lat`, `lon`, `units`
(`metric`: °C, km/h, mm; `imperial`: °F, mph, inches), and an optional display `name`
(at most 23 bytes; Open-Meteo returns no place name, so coordinates are shown without
it). The forecast uses the location's local time (`timezone=auto`).

Hourly results are requested in groups of up to 24 fields and merged only if all
timestamps match. The first response fixes the time window for subsequent
requests. All requests in a call share a 15-second budget, and each body is
limited to 8 KiB. Callers supply reusable result storage (up to about 35 KiB for
24 hours); it is valid only on success. Unsupported fields remain missing,
not zero. Daily sunrise and sunset are local timestamps. The numeric `weather_code`
is exposed as text by `WeatherReport::description(row)` using the build-time mapping in
`config/weather_code_descriptions.json`; a daily code summarizes the most
severe condition that day, not the current condition.

The ESP32 transport (`hal/https`) verifies TLS with the certificate bundle. It
requires an existing Wi-Fi connection and a synchronized UTC clock, which the
firmware establishes before each fetch.

The weather page (`weather/direct.cpp`) calls `fetch_current` and `fetch_daily(5)`
and maps them into its `Model`: values are rounded, conditions are stored as WMO
codes and drawn with their description text (main card and each forecast day),
today's high/low, rain chance, and sunrise/sunset come from the first daily row,
and a missing rain chance is shown as `--`. Equal sunrise and sunset times (polar day or
night) are shown as `--:--`. A missing required value (temperatures,
code, humidity, wind, day/night, sunrise/sunset) fails with `parse_error` and keeps
the previous data. Hourly data is not shown yet.

The client and mapping use static or caller-supplied buffers. The ESP-IDF Wi-Fi, TLS,
and `esp_http_client` stacks allocate internally during a connection; that SDK heap use is
accepted, and the transport closes and frees its client after every request. The transport
reads the body in bounded chunks on a single worker task with its own URL and response
storage. The caller stops waiting at the deadline even when an SDK call takes longer.
An expired request keeps the worker slot until it returns and cleans up; new requests
fail fast while that slot is busy. The caller never frees a client still in use.

The hybrid design chooses the source per dashboard via `settings.source`. Stage 1 implements
the weather dashboard's single direct source (`"open-meteo"`, also the default) and the Clock's
local source. An unsupported explicit source on the weather page fails the fetch with
`bad_settings`; the Clock does not consult `settings.source`. The server path below is planned:

| `source` | Who fetches | Use when |
|---|---|---|
| the declared `direct_source`, e.g. `"open-meteo"` | the dashboard's `fetch_direct`, over HTTPS | a public API is small, needs no OAuth, and its key may live on the device |
| `"server"` | the framework's generic server fetcher, then the dashboard's `parse` | the data needs OAuth (calendar, mail), private credentials, merging several services, or heavy processing |
| omitted | the declared `direct_source`; else `"server"` if `parse` exists; else local | |

The portable parser validates the source token and requires top-level server settings for
`"server"` on enabled pages, but does not check per-dashboard provider capabilities. Direct
and server data are intended to fill the same `Model` so rendering and freshness are
source-agnostic.

### Server contract (version 1)

The server is any HTTP(S) service you run (home PC, NAS, Home Assistant add-on, cloud
function). It is configured once and shared by all dashboards that use it:

```json
"server": { "base_url": "https://dash.example.lan:8443/e1001", "token": "...", "timeout_s": 10 }
```

- **Request:** `GET {base_url}/v1/dashboards/{id}?schema={schema_version}` with
  `Accept: application/json` and `Authorization: Bearer {token}` when a token is set. A
  dashboard may override the URL with `settings.path` (relative to `base_url`) and pass
  extra `settings.query` parameters, so one server can serve, for example, two calendars.
- **Response 200**, at most 16 KiB:

  ```json
  { "id": "weather", "schema": 1, "generated_at": "2026-12-27T09:15:00+02:00",
    "data": { "...": "fields defined by src/dashboards/weather/server.schema.json" } }
  ```

- **Validation (framework, portable `core/` code, unit-tested):** `id` and `schema` must
  match the dashboard; otherwise `parse_error` and the cached model is kept. Then `parse`
  validates `data` field by field; a partially valid payload is rejected, never half-applied.
- **Freshness:** `generated_at` becomes the model's update time, so a server serving old
  data shows the stale badge exactly as a failed fetch would.
- **Errors:** non-200 status maps to `http_error`, connect/read timeout to `timeout`; the
  device never retries within a wake. `204 No Content` means "no data" and shows the
  dashboard's empty state.
- **Transport:** HTTPS is verified with the Arduino-ESP32 certificate bundle; a LAN server
  with a private CA may set `server.ca_cert` (PEM file in the configuration image).
  Plain `http://` is accepted only on private addresses and shows a warning on the status
  page, because the token would travel unencrypted. Phase 2's parser checks only URL
  syntax; it cannot establish that a hostname resolves privately. Phase 4 must enforce
  this in the transport after resolving the destination, before sending credentials.
- **Versioning:** changing a dashboard's `Model` or payload bumps `kSchemaVersion`; the
  server sees the requested version in the query and can serve old and new devices.

The planned `tools/sample-server.py` (Python standard library) will serve dashboard sample
payloads under this contract, so the server path can be tested locally. Server-rendered
bitmaps are out of scope; JSON keeps the shared top bar, UI kit, and preview authoritative.

## Configuration

One JSON document, `config/device.json` (git-ignored; template `config/device.example.json`).
The firmware build packs it, when present, into a LittleFS image for the `spiffs` partition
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
  "server": { "base_url": "https://dash.example.lan:8443/e1001", "token": "...", "timeout_s": 10 },
  "dashboards": [
    { "id": "clock", "enabled": true },
    { "id": "weather", "enabled": true,
      "schedule": [ { "from": "06:00", "to": "22:00", "every": 30 } ],
      "settings": { "source": "open-meteo", "name": "Tel Aviv-Yafo", "lat": 32.08, "lon": 34.78, "units": "metric" },
      "_settings_via_server": { "source": "server", "query": { "calendar": "family" } } }
  ]
}
```

- Order of `dashboards` is the switching order; `enabled: false` hides one.
- `settings` is passed only to that dashboard; `source` selects direct or server (see
  "Data sources"). `server` is required only if some enabled dashboard uses it. The
  underscore-prefixed alternative above is a template comment; a future server-only
  dashboard must not be listed until compiled into this firmware.
- Keys starting with `_` are comments and are ignored, so the template can show
  alternatives such as `_settings_via_server`; filtering applies recursively.
- The portable parser in `core/config.hpp` and `core/config.cpp` accepts at most 8 KiB of
  JSON, caps ArduinoJson's document allocator at 24 KiB and nesting at 12, and stores the
  resulting model and compact per-dashboard settings in fixed-size buffers. Invalid syntax,
  unknown fields/IDs, duplicate IDs, invalid types/ranges/windows, or capacity exhaustion
  return a path and reason. Unknown fields identify the containing object without echoing
  the raw key. Parsing is transactional: a failed parse leaves the caller's
  previous model unchanged. Dashboard entries must have unique compiled IDs and an explicit
  `enabled` boolean; at least one must be enabled. Enabled indices retain the configured order.
- A dashboard schedule's presence is distinct from its value: an explicit empty schedule
  overrides the device default and disables scheduled updates for that dashboard. Settings
  are preserved as compact JSON for direct and future server implementations. A present source
  must be a nonempty ASCII token (letters, digits, dot, underscore or hyphen); `"server"`
  requires the top-level server object when its dashboard is enabled. See "Data sources"
  for the distinction between parser validation and fetch-time support.
- Validation is portable source code. The firmware reads `/device.json` at boot
  (`hal/config_store`, never formatting the partition) and shows a full-screen
  **Device setup needed** page naming the path and reason when it is missing or invalid.
  `tools/build.ps1 Firmware` validates a snapshot of `config/device.json` with the same
  parser before building `e1001-config.bin`. If validation fails, it leaves the previous
  ZIP untouched; if the file is absent, it warns and omits the image.
- Secrets live only in `config/device.json` and the generated image, never in tracked files.

## Schedule

A schedule is a list of `[from, to)` windows in local time with `every` minutes.

- `every > 0`: update at `from`, `from + every`, ... while inside the window; cadence is
  anchored to the window's local start.
- `every = 0`, or a time outside every window: no scheduled updates.
- `to` earlier than `from` wraps past midnight; `"24:00"` is allowed as an end.
- Empty windows, overlaps (including across midnight), malformed times, or `every` outside
  0..1440 are configuration errors. Windows are half-open `[from,to)`; `24:00` cannot be a
  start.
- **Scope:** the device `schedule` is the default; a dashboard's own `schedule` overrides it.
  Only the dashboard on screen is refreshed on schedule, so the next timer wake comes from
  the current dashboard's effective schedule.
- `core::next_update(now_epoch_seconds, one_dashboard_schedule, to_local, context)` returns
  the first scheduled UTC minute strictly after `now`, or no value. The injected calendar
  converter maps each candidate instant to local time, making the function deterministic and
  independent of platform timezone globals. Nonexistent wall-clock ticks during a spring
  jump do not occur; repeated wall-clock ticks during a fall-back transition are evaluated
  at each real instant. The fixed eight-day search bound covers recurring daily windows
  without unbounded wake work. This API accepts one effective schedule only; it does not
  enumerate dashboards or fetch data.

## Wake cycle

This is the planned deep-sleep flow. See "Current code" for stage 1's polling behavior.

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
- **Top bar** (shared, 48 px, white on black; `ui::draw_top_bar(const TopBarModel&)`,
  composed by `core::render_dashboard`; dashboards cannot change it): dashboard icon and
  title on the left (shortened with "..." before the dots); page dots (filled = current)
  in the centre; on the right, from the edge inwards: battery gauge with percentage
  (inverted white chip when low), Wi-Fi icon (with a cross after a failed connection), and
  data freshness: "Updated HH:MM" when fresh, an inverted chip "Stale HH:MM" (timer icon)
  or "Failed HH:MM" (warning icon) otherwise.
- **Content area:** `ui::style::kContent`, below the bar with a 16 px margin (768 x 400),
  16 px gaps, 8 px steps, 2 px rounded card outlines. Tokens live in `src/ui/style.hpp`;
  fonts, icon sizes, and states follow `.github/instructions/ui.instructions.md`.
- **Standard states** (framework-drawn): with a model, stale/failed data is drawn normally
  and flagged in the top bar; without one, `ui::draw_error_panel` names the dashboard, the
  `FetchStatus` text, and what to do next. `ui::draw_charge_screen` is the full-screen
  critical-battery page.
- **Battery.** Read once per wake (ADC GPIO1, enable GPIO21, divider x2). Below 15 %:
  warning icon and scheduled intervals doubled; below 5 %: "Please charge" screen and
  sleep until a button press.

## Preview

The `preview` environment compiles everything except the device-only code and runs
`preview.cpp`, which renders through the same `core::render_dashboard` as the device.
`.\tools\build.ps1 Preview` writes to `out/preview/`:

- `<id>-<state>.png` for every registered dashboard and each `core::SampleState`:
  `ok`, `stale`, `failed` (cached data, last fetch failed), `error` (no data), `low_battery`;
- `system-charge.png` (critical battery), `system-setup.png` (rejected configuration), and
  `system-icons.png` (every named icon in `ui::icon::kCatalog` with its set and code);

plus the contact sheet `out/dashboard.png`. Sample states use a fixed time (Sunday
27 December 2026, 09:41) so images are reproducible. The native Unity target
(`pio test -e native`) covers config, scheduling, Open-Meteo, weather mapping, page status,
and the SHT4x decoder independently of the preview.

`.\tools\build.ps1 Run <id> [-State <state>]` renders only the selected dashboard
and sample state (`ok` by default), preserving the full contact sheet.
`Config-Check` uses the same native executable to validate a local JSON file through
`core::parse_config`, without rendering or printing configuration values.

## Roadmap

| Phase | Scope | Verified by | Status |
|---|---|---|---|
| 1 | Folder structure, dashboard contract, registry, top bar, UI kit, preview of all states; clock and weather views with sample data | Preview PNGs, firmware build | Done |
| 2 | Portable configuration model/parser, schedule validation/calculation, native Unity tests | `pio test -e native`, Preview and Firmware builds | Done; config is loaded from LittleFS at boot |
| 3 | Wake cycle, buttons, deep sleep, RTC state, partial refresh, battery | Device | |
| 4 | Wi-Fi, time sync, HTTP wrapper, cache, config image in the ZIP, generic server fetcher and envelope check | Unit tests + device | Wi-Fi, NTP, HTTPS transport, config image done (not yet tested on the device); cache and server fetcher pending |
| 5 | Clock and weather data sources; weather supports both `open-meteo` (direct, no API key) and `server`; clock reads the SHT4x; `tools/sample-server.py` | Unit tests, preview, device against both sources | Weather `open-meteo` and clock SHT4x implemented and unit-tested; SHT4x still needs device validation; server source pending |
| Later | Status page, microSD config import, OTA, buzzer/LED feedback | Device | |

ArduinoJson 7 (MIT) is approved for phase 2 (configuration and API parsing); pin it in
`platformio.ini`. LittleFS and the HTTPS certificate bundle come with Arduino-ESP32.

## Current code

```text
dashboards/<id>  --make_ops-->  core::DashboardOps  <--  dashboards/registry.cpp (kAll)
                                        |
core::render_dashboard(ops, model, ScreenState, frame)
  ui::Surface -> ui::draw_top_bar + ops.draw(content canvas) or ui::draw_error_panel
                                        |
src/firmware.cpp (ESP32-S3)                    src/preview.cpp (Windows)
  stage 1: config, Wi-Fi/NTP, live data          every dashboard x SampleState
  writes frame to UC8179                         writes PBM -> tools/preview-png.py
```

- **One renderer, two hosts.** `ui/`, `core/`, and dashboard views use only the C core of
  U8g2 and the standard library, so they compile for the ESP32-S3 (`e1001`) and Windows
  (`preview`) and produce identical frames.
- **Frame contract.** `ui::Frame` is row-major, 100 bytes per row, MSB first, and
  `1 = black` (PBM convention). The UC8179 expects `0 = black`, so the firmware sends it
  inverted. Both hosts read this one buffer; never draw separately per host.
- **Firmware (stage 1).** Deselect the microSD card (it shares the SPI bus), set the
  three buttons as inputs with pull-ups, initialise the panel on HSPI, and load
  `/device.json` (setup screen on failure). Pages follow the enabled order, each with its
  own model buffer and `core::PageStatus`. A page is drawn at once (cached data or a
  waiting panel); if it is due (`core::fetch_due`: never attempted, or a scheduled tick
  passed since the last attempt) the firmware connects Wi-Fi (15 s), syncs NTP (10 s),
  calls `fetch_direct`, switches Wi-Fi off, and redraws. Refresh fetches now; while awake
  the current page is re-checked every second. The top bar shows real freshness
  (`core::freshness`), update time, and the last Wi-Fi result; battery is hidden. Local
  pages (clock) only need Wi-Fi to set the clock; SHT4x readings use I2C and are refreshed
  on the clock page's schedule or by Refresh. The clock's sensor card shows "--" until a
  valid reading arrives and retains its previous reading after a failed read. Clock pages
  show their error panel until the time is valid; while it is invalid, retries use a fixed
  one-minute interval instead of the schedule. When the visible Clock has valid time, a
  minute change redraws it without fetching data, including during schedule pauses.
  These clock-only redraws use partial refresh, supplying the previous frame after
  hibernation; the next redraw after `display.full_refresh_every` partials (default 10)
  is full. Other draws are full. The panel hibernates after each refresh.
  A timer debounces buttons independently of rendering and network work; presses
  are handled in order from a bounded queue as the loop becomes available.
  No device deep sleep, persistent cache, or battery yet; data is lost on reset.
- **Build outputs.** A merged image (bootloader 0x0, partition table 0x8000, OTA data
  0xE000, app 0x10000) using the 32 MB `default_32MB.csv` layout, checked by
  `tools/verify-image.py` before packaging, plus `e1001-config.bin` (LittleFS, 0x1910000)
  when `config/device.json` exists.
