# Design

Status: **live Clock and Weather, independent schedules, persistent cache, RTC recovery,
shared device snapshots, and opt-in deep sleep implemented**. Timed wakes, retained readings,
and RTC recovery still need E1001 validation. Cached-first navigation and Status are
implemented, including persistent device alerts and battery voltage on Status.
Automatic clock recovery shares one hourly limit across pages. Battery accuracy and
power policy are pending.
"Current code" at the end describes what runs today; the roadmap lists what is next.
Update each section's status as phases land.

## Goals and invariants

1. Several dashboards; Left and Right switch between the enabled ones, in configured order.
2. When enabled, deep sleep resumes after pending work, with the panel hibernated.
   Stay awake if wake sources cannot be armed, if a button is held, or if the
   configured storage failure policy requires it. The default is awake mode.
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
| `sensor.cpp` | both | Clock applies a verified reading with `update_sht4x` and exposes its last-good reading with `cached_sht4x`, without touching hardware |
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
  std::optional<sht4x::Reading> (*cached_sht4x)(const void* model);
  // phase 4/5:
  // FetchStatus (*parse)(JsonObjectConst data, void* model);
};
}
```

`core::make_ops<Model, draw, sample>()` builds the table from typed functions and checks
at compile time that `Model` is trivially copyable and fits the buffer's size and alignment.
Both hosts call `init_model` on aligned storage before any callback accesses it as a `Model`.
`core::make_sht4x_ops` adds the typed callbacks for applying and reading an indoor measurement.
`src/dashboards/registry.cpp` declares each `kDashboard` and lists it in `kAll`; that is
the only place that names dashboards.

A dashboard with neither `fetch_direct` nor `parse` does not wake Wi-Fi for data. The clock
may connect only when needed to obtain a valid system time; its SHT4x readings use I2C.

Isolation rules enforced by the framework, not by each dashboard:

- **Drawing area.** `draw` receives a canvas clipped to the content area below the top bar;
  it cannot draw over the bar or outside its area.
- **Shared data.** Views receive a read-only `ViewContext::device` snapshot for the
  duration of the draw. They do not inspect another page's model or trigger I/O.
- **Time budget.** Each Open-Meteo client call has a 15 s budget; the weather dashboard
  makes separate current and daily calls. The HTTP wrapper bounds the caller's wait and caps
  body size. Dashboards never touch Wi-Fi, sleep, the panel, or buttons.
- **Data.** A dashboard writes only its own `Model` buffer. The framework retains the
  visible page across deep sleep and validates schema, size, and checksum on cache load.
- **Local sensor.** The HAL reads and CRC-validates an SHT4x frame before calling the
  dashboard's update callback. The callback validates and applies the complete reading;
  sensor errors leave the last good model intact.
- **Failure.** On a fetch error the framework keeps the last drawable model and shows it with a
  Failed badge. Stale means a data tick is overdue, the age threshold was reached, or the age
  is unknown. With no drawable model it draws a standard error card naming the dashboard and
  the `FetchStatus`.
- **Removal.** Deleting a folder and its registry line removes it; configuration entries
  with an unknown `id` are rejected, whether enabled or disabled.

### Shared device snapshot

- **Time:** local time, UTC epoch, and the source (existing system time, PCF8563, or confirmed
  NTP). Unusable time has no source. The most recent known time source survives deep sleep.
- **Indoors:** Clock's data fetches, including manual Refresh, are the only SHT4x sampling
  events. The framework publishes the last good reading, its sample time, and whether
  the latest Clock fetch failed at the sensor. An error never replaces a good reading.
  Deep sleep retains the reading and its fetch status even when Weather is visible.
  A cold boot restores it from the existing Clock record if Clock and its flash cache
  are enabled. There is no additional flash record, write, sample, or wake.
- **Connectivity:** last station connection result and the times of its last attempt
  and last success. A failure does not erase the last success. These fields survive
  deep sleep, not a cold boot; the result does not imply the radio is still on.
- **Battery:** the snapshot carries measured millivolts when available, with the sample
  time if known. A failed reading replaces the previous reading with unknown. Only
  Status displays voltage; firmware does not estimate charge percentage.

Snapshot timestamps use UTC epoch seconds, with zero for an unknown timestamp.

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
    { "from": "00:00", "to": "06:00", "every_seconds": 0 },
    { "from": "09:00", "to": "20:00", "every_seconds": 900 }
  ],
  "display": { "full_refresh_every": 10 },
  "retry_failed_fetches": false,
  "power": { "deep_sleep": false, "idle_check_minutes": 0 },
  "cache": {
    "dashboards": { "policy": "interval", "interval_minutes": 60 },
    "selected_page": { "policy": "interval", "interval_minutes": 60 },
    "write_failure": "warn_and_sleep"
  },
  "server": { "base_url": "https://dash.example.lan:8443/e1001", "token": "...", "timeout_s": 10 },
  "dashboards": [
    { "id": "clock", "enabled": true,
      "_display_schedule": [ { "from": "06:00", "to": "24:00", "every_seconds": 300 } ] },
    { "id": "weather", "enabled": true,
      "schedule": [ { "from": "06:00", "to": "22:00", "every_seconds": 1800 } ],
      "_stale_after_minutes": 60,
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
- `display_schedule` is optional and accepted only on Clock. Omit it or use `[]` for no
  extra redraws. It uses the same window syntax as a data schedule but does not inherit
  the device default. `stale_after_minutes` is optional per dashboard: `0` (default)
  keeps schedule-relative freshness; `1..65535` also marks data stale at that age.
  Neither setting changes when regular data fetches occur.
- `retry_failed_fetches` is optional and defaults to `false`. Enable it to retry failed
  fetches as described below. It is separate from system-time recovery.
- `power.deep_sleep` defaults to `false`. With sleep enabled and a valid clock,
  `power.idle_check_minutes` sets the interval for a wake with no fetch or redraw if there
  is no future scheduled update. `0` (default) uses button wake only. An invalid clock
  uses an hourly recovery timer instead.
- `cache.dashboards` sets one flash policy for all dashboards, enforced per dashboard.
  `cache.selected_page` sets a separate policy for selection changes. `always` writes after
  each successful fetch or change; `interval` writes on the next applicable event once the
  configured interval has elapsed and time is valid; `off` skips flash reads and writes
  without deleting records or disabling retention between deep-sleep wakes. Omitted policies
  default to 60 minutes; explicit `interval` policies require `interval_minutes` (1..65535).
  No extra wake or deferred write is scheduled: after a restart, a previously saved page
  may return even if a newer selection was left on screen.
- `cache.write_failure` defaults to `warn_and_sleep`; `warn_and_stay_awake` keeps the device
  awake until restart to preserve the in-memory data. Both show a top-bar warning.
- Validation is portable source code. The firmware reads `/device.json` at boot
  (`hal/config_store`, never formatting the partition) and shows a full-screen
  **Device setup needed** page naming the path and reason when it is missing or invalid.
  Repair the local file with `.\tools\build.ps1 Config-Check`, rebuild, and flash only the
  configuration image if this firmware and its partition layout are already installed.
  A button initialization failure instead shows **Device startup failed** and asks for a
  restart. Neither path formats storage, starts Wi-Fi, or automatically retries setup.
  `tools/build.ps1 Firmware` validates a snapshot of `config/device.json` with the same
  parser before building `e1001-config.bin`. If validation fails, it leaves the previous
  ZIP untouched; if the file is absent, it warns and omits the image.
- Secrets live only in `config/device.json` and the generated image, never in tracked files.

## Schedule

A schedule is a list of `[from, to)` windows in local time. Each window specifies either
`every_seconds` (seconds, 0..86400, multiples of 60) or the legacy `every` (minutes,
0..1440), but not both. Both forms use minute-resolution scheduling.

- A positive cadence updates at `from`, `from + cadence`, ... while inside the window; cadence is
  anchored to the window's local start.
- A cadence of 0, or a time outside every window: no scheduled updates.
- `to` earlier than `from` wraps past midnight; `"24:00"` is allowed as an end.
- Empty windows, overlaps (including across midnight), malformed times, or out-of-range
  cadences are configuration errors. Windows are half-open `[from,to)`; `24:00` cannot be
  a start.
- **Scope:** the device `schedule` is the default; a dashboard's own `schedule` overrides it.
  Only the dashboard on screen is refreshed on schedule. Timer wakes use the earliest data,
  retry, or display deadline; when several are due, data takes priority over retry, then
  display. Any actual redraw satisfies a pending display tick.
- **Data vs. display:** Clock's optional `display_schedule` redraws the local time and
  existing readings without accessing Wi-Fi or the SHT4x. Display-only work skips its
  quiet hours and requires valid system time. Its windows do not suppress normal redraws
  after a data fetch or button action. Manual Refresh fetches and redraws immediately.
- **Backoff:** with valid system time and `retry_failed_fetches: true`, a failed fetch
  can trigger up to three retries, after successive waits of 5, 15, and 30 minutes.
  Bad settings and time-recovery failures are excluded. The failed attempt, retry
  deadline, and actual retry must be in enabled data windows. A regular tick or manual
  fetch takes priority and starts a new retry sequence on failure; a success ends it.
  Retrying does not consume the next regular data tick. Invalid time instead uses one
  device-wide clock recovery deadline, with no display-only wakes or fast retries.
- `core::next_update(now_epoch_seconds, one_dashboard_schedule, to_local, context)` returns
  the first scheduled UTC minute strictly after `now`, or no value. The injected calendar
  converter maps each candidate instant to local time, making the function deterministic and
  independent of platform timezone globals. Nonexistent wall-clock ticks during a spring
  jump do not occur; repeated wall-clock ticks during a fall-back transition are evaluated
  at each real instant. The fixed eight-day search bound covers recurring daily windows
  without unbounded wake work. This API accepts one effective schedule only; it does not
  enumerate dashboards or fetch data.

## Wake cycle

The awake loop is also the fallback when deep sleep is disabled or cannot be entered.

```mermaid
stateDiagram-v2
  [*] --> Boot
  Boot --> LoadState: read wake cause, RTC state, config
  LoadState --> Setup: config invalid
  LoadState --> Act
  Act --> Render: startup, switch, or display-only tick
  Act --> Fetch: Refresh or timer when due
  Render --> Fetch: startup if due, or after navigation linger if still due
  Fetch --> SleepCheck: render result and hibernate panel
  Render --> SleepCheck: no fetch needed
  Act --> SleepCheck: idle timer, no fetch or redraw
  SleepCheck --> Act: button work pending or sleep disabled
  SleepCheck --> Sleep: sleep enabled, buttons released
  Sleep --> [*]: scheduled or idle timer, and button wake
```

- **Wake causes.** Power-on/reset, timer, or ext1 on GPIO3 (Refresh), GPIO4 (Right),
  GPIO5 (Left), all active low. The waking button performs its normal action once,
  and all buttons must be released and debounced before sleeping again.
  GPIO3 is a strapping pin: verify on hardware that holding Refresh at reset is harmless.
- **Switch.** Left/Right wrap through enabled dashboards followed by Status and Alerts. Dashboards
  show their cached model or waiting panel immediately. After drawing, the device waits
  awake for three seconds without starting automatic updates. Each further switch
  restarts the timer for the newly displayed dashboard. When it elapses, only the
  visible page is checked for due work. Manual Refresh cancels the wait and fetches
  immediately, regardless of the schedule.
- **Status.** Shows time and its source, last successful Wi-Fi connection (local date
  and time, when known), last update error, the previous dashboard's next update if
  returning now, battery when measured, and the firmware source revision. The source
  revision is generated at build time; `-dirty` indicates uncommitted tracked changes.
  No dashboard updates run while Status is visible. Refresh updates the battery reading
  and attempts clock recovery immediately if time is invalid; hourly clock recovery still runs.
  Status survives deep sleep but is not saved as the cold-boot dashboard.
- **Alerts.** Uses the same wake behavior as Status: no dashboard fetches while open,
  but hourly clock recovery still runs if time is invalid. Refresh acknowledges
  the entries instead of running a fetch. Like Status, it is not saved as the boot page.
- **Retained state.** RTC memory preserves the current dashboard ID, latest model and
  fetch state, plus the shared indoor reading and connectivity history, through deep
  sleep. LittleFS keeps two alternating
  records per cache key (schema, size, timestamp, sequence, checksum), so an interrupted
  write can leave the previous record readable. A cold boot restores the last saved
  enabled dashboard or falls back to the first. Cache data has no expiry; if the system
  clock is invalid or behind the recorded update time, the model is not marked fresh.
  Reflashing the configuration partition replaces the cache too.
- **Network and time.** Wi-Fi connects only for a network fetch or when time is invalid.
  While connected, NTP runs if time is invalid or the last confirmed sync is at least a
  day old. A confirmed sync updates the PCF8563 RTC; a timeout does not discard a usable
  system time. Wi-Fi is switched off before rendering.
  System time survives deep sleep; if invalid on boot, the firmware tries the PCF8563
  before relying on network recovery. A low-voltage RTC reading is rejected; local time
  uses the POSIX `tz`. Until time is valid, the next automatic recovery attempt is due
  one hour after a failed attempt. This deadline survives deep sleep and does not reset
  when changing pages. A dashboard or Status Refresh can retry immediately; Alerts
  Refresh only acknowledges alerts. On a dashboard, a successful recovery can continue
  into that dashboard's update. Status and Alerts recover time without fetching a dashboard.

## Display and UI

- **Refresh policy.** All actual draws use a full refresh. An idle timer check does not
  redraw. The previous framebuffer is not retained across deep sleep, so the firmware
  does not attempt partial refresh on wake. `display.full_refresh_every` remains accepted
  for compatibility and is unused while all draws are full.
- **Top bar** (shared, 48 px, white on black; `ui::draw_top_bar(const TopBarModel&)`,
  composed by `core::render_dashboard`; dashboards cannot change it): dashboard icon and
  title on the left (shortened with "..." before the dots); page dots (filled = current)
  near the centre; on the right, from the edge inwards: battery gauge with percentage
  (inverted white chip when low), Wi-Fi `Off` (`Off !` if the last connection failed),
  a `Storage` or `RTC` warning when applicable, and
  data freshness: "Updated 5m" when fresh, an inverted "Stale 3h" (timer icon) or
  "Failed 3h" (warning icon) otherwise. Age is elapsed time since the last good data,
  including the last good indoor reading on Clock. It is calculated at redraw only
  (`<1m`, whole minutes/hours/days, or `age ?` when unknown). Reaching the age
  threshold does not wake or redraw the device, erase the cache, or hide fetch failures.
  The radio is off at redraw; there is no extra redraw during a connection attempt.
  A bell and count show unread alerts at the next redraw. Status and Alerts have no
  data-freshness badge.
- **Content area:** `ui::style::kContent`, below the bar with a 16 px margin (768 x 400),
  16 px gaps, 8 px steps, 2 px rounded card outlines. Tokens live in `src/ui/style.hpp`;
  fonts, icon sizes, and states follow `.github/instructions/ui.instructions.md`.
- **Standard states** (framework-drawn): with a model, stale/failed data is drawn normally
  and flagged in the top bar; without one, `ui::draw_error_panel` names the dashboard, the
  `FetchStatus` text, and what to do next. `ui::draw_charge_screen` is the full-screen
  critical-battery page.
- **Battery.** On a successful boot or wake, before dashboard work, enable the ADC
  divider (GPIO21 high), settle, average calibrated readings on GPIO1, and turn the
  divider back off. The [Seeed reference](https://wiki.seeedstudio.com/reterminal_e10xx_with_arduino_peripherals/)
  specifies a x2 divider. Status shows volts or `Not measured` for failed or
  implausible readings. Refresh on Status can resample without a dashboard fetch.
  No voltage is written to flash or RTC retention. Voltage alone does not indicate
  state of charge, charging, or USB power. There are no new wakes, alerts, schedule
  changes, or charge-screen transitions. Warning and critical policies require
  measurement on the device and a separate decision.

## Alerts

- The firmware logs time/RTC and storage errors, indoor sensor failures, and the
  visible dashboard's failed updates. Low-battery alerts are not enabled with
  voltage-only sensing. Alert checks use existing work: no extra wake timer,
  hidden-dashboard monitoring, buzzer, or automatic switch to the Alerts page.
- The Alerts page lists up to eight records, most recently changed first. Each
  records a source, severity, first occurrence (or unknown time), and whether the
  fault is active or resolved. Refresh acknowledges all without resolving active
  faults. The same active fault and reason do not create a new record or write;
  a new reason or a recurrence after recovery is unread.
- Resolved or acknowledged alerts expire after seven days, checked during normal
  operation. If their transition time was unknown, the seven-day period starts
  when time becomes valid. Active unread faults do not expire by age. A still
  active acknowledged fault stays suppressed after expiry until it changes or
  clears. When full, the list reuses expired slots first, then the oldest resolved
  or acknowledged record, then the oldest active unread record.
- Alert changes are saved in a separate versioned, checksummed dual-slot LittleFS
  record, independent of dashboard and selection cache policies. On a write
  failure, pending alerts survive deep sleep and can be retried on a later wake
  or alert change, but may not survive a restart. The shared storage warning and
  `cache.write_failure` policy apply; the failed write is not retried in a loop.

## Preview

The `preview` environment compiles everything except the device-only code and runs
`preview.cpp`, which renders through the same `core::render_dashboard` as the device.
`.\tools\build.ps1 Preview` writes to `out/preview/`:

- `<id>-<state>.png` for every registered dashboard and each `core::SampleState`:
  `ok`, `stale`, `failed` (cached data, last fetch failed), `error` (no data), `low_battery`;
- `system-status.png` and `system-status-unmeasured.png` (diagnostics with and without battery voltage),
  `system-alerts.png` (persistent fault list), `system-charge.png` (preview-only critical battery state),
  `system-setup.png` (rejected configuration), `system-startup-error.png` (button initialization failed),
  `system-storage-warning.png` (failed fetch with unknown-age cached data and a storage warning), and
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
| 3 | Wake cycle, buttons, deep sleep, RTC state, battery | Device | Opt-in sleep, RTC recovery, and diagnostic battery voltage implemented; hardware validation and battery policy pending |
| 4 | Wi-Fi, time sync, HTTP wrapper, cache, config image in the ZIP, generic server fetcher and envelope check | Unit tests + device | Wi-Fi, NTP, HTTPS transport, cache and config image implemented; server fetcher pending |
| 5 | Clock and weather data sources; weather supports both `open-meteo` (direct, no API key) and `server`; clock reads the SHT4x; `tools/sample-server.py` | Unit tests, preview, device against both sources | Weather `open-meteo` and clock SHT4x implemented and unit-tested; SHT4x still needs device validation; server source pending |
| Later | Status page, microSD config import, OTA, buzzer/LED feedback | Device | Status page implemented; remaining items pending |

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
  config, live data, cache and wake cycle      every dashboard x SampleState
  writes frame to UC8179                         writes PBM -> tools/preview-png.py
```

- **One renderer, two hosts.** `ui/`, `core/`, and dashboard views use only the C core of
  U8g2 and the standard library, so they compile for the ESP32-S3 (`e1001`) and Windows
  (`preview`) and produce identical frames.
- **Frame contract.** `ui::Frame` is row-major, 100 bytes per row, MSB first, and
  `1 = black` (PBM convention). The UC8179 expects `0 = black`, so the firmware sends it
  inverted. Both hosts read this one buffer; never draw separately per host.
- **Firmware.** Deselect microSD (it shares SPI with the panel), set the button pull-ups,
  and validate `/device.json`; if invalid, draw the setup screen and stay awake. A timer
  debounces buttons independently of rendering and network work, and a bounded queue
  keeps press order. Only the visible page is checked for scheduled work; while awake it
  is checked once a second. A network fetch has a 15-second Wi-Fi connect limit, a
  10-second NTP wait when sync is needed, and the request's own deadline. Clock's SHT4x
  card shows `--` until a good reading and keeps the last reading after failure.
  Display-only ticks never trigger sensor sampling. Without usable time, Clock shows an
  error panel and the shared hourly recovery deadline governs automatic retries on all
  pages. Battery voltage is diagnostic only.
- **Build outputs.** A merged image (bootloader 0x0, partition table 0x8000, OTA data
  0xE000, app 0x10000) using the 32 MB `default_32MB.csv` layout, checked by
  `tools/verify-image.py` before packaging, plus `e1001-config.bin` (LittleFS, 0x1910000)
  when `config/device.json` exists.
