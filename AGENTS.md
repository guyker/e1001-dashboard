# AGENTS.md

<!-- Router for AI agents and new developers. Keep it short: it is read on every task.
     Put detail in the files it points to, not here. -->

## What this repository is

Custom firmware for the **Seeed reTerminal E1001**, a 7.5-inch 800 x 480 black-and-white
e-paper display with an ESP32-S3 (8 MB PSRAM, 32 MB flash) and three top buttons. It shows
multiple dashboards that refresh on a schedule and sleep in between, so it runs for weeks
on battery. What must never break: the device must always wake, refresh, and go back to
sleep; a broken dashboard must not stop the others; the Windows preview must render the
same pixels as the device.

## Map

| Path | What it is | Read first |
|---|---|---|
| `src/ui/` | Portable UI kit: canvas, geometry, style tokens, icons, widgets, top bar, error/charge states | `.github/instructions/ui.instructions.md` |
| `src/core/` | Portable framework: dashboard contract (`dashboard.hpp`), registry lookup, screen composition, sample states | `DESIGN.md` Dashboard contract |
| `src/dashboards/` | One folder per dashboard plus `registry.cpp`, the only list of dashboards | `.github/skills/e1001-add-dashboard/SKILL.md` |
| `src/firmware.cpp` | ESP32-S3 entry point: panel, buttons, config, fetch, cache, and opt-in sleep/wake | `DESIGN.md`, `.github/instructions/firmware.instructions.md` |
| `src/preview.cpp` | Windows entry point: renders every dashboard x state as PBM | `DESIGN.md` Preview |
| `tools/` | Build, preview, packaging, image verification, weather code generation | `.github/skills/e1001-dev-loop/SKILL.md` |
| `FLASH-WINDOWS.md` | Flashing guide shipped in the firmware bundle | - |
| `config/device.example.json` | Configuration template; real `config/device.json` is git-ignored (secrets) | `DESIGN.md` Configuration |

Dependencies and their pinned versions live in `platformio.ini`. `DESIGN.md` describes the
approved target structure (`src/app`, `core`, `ui`, `hal`, `dashboards`); phases 1 and 2
portable core, firmware config loading, scheduling, Wi-Fi/NTP, live weather, and the
SHT4x sensor are implemented. Cache, RTC recovery, and opt-in deep sleep are implemented
but need device validation. Status shows battery voltage; battery policy and the server source
are pending. Includes are rooted at `src/`
(`#include "ui/canvas.hpp"`). To add or change a dashboard, use
`.github/skills/e1001-add-dashboard/SKILL.md`.

## Build and test

```powershell
.\tools\build.ps1 Preview    # native build, writes out\preview\*.png and out\dashboard.png
.\tools\build.ps1 Firmware   # ESP32-S3 build, writes out\e1001-windows.zip
.\tools\build.ps1 CompileDb  # compile_commands.json for the C++ language server
pio test -e native          # native Unity tests (or .\tools\build.ps1 Test)
```

Traps:
- Never upload, flash, or open a serial port from the development workflow. Device
  operators flash the packaged ZIP separately using `FLASH-WINDOWS.md`.
- The preview proves pixels only. Refresh timing, ghosting, buttons, sleep, battery, and
  Wi-Fi need the real E1001; say so when a change depends on them.
- `pio` may not be on `PATH`; the build script falls back to `~\.platformio\penv\Scripts\pio.exe`.
  Set `PYTHONIOENCODING=utf-8` when calling `pio` directly, or some commands crash on output.

## Where knowledge lives

| Kind | Where | Changes how |
|---|---|---|
| What the system is (design, flows, contracts) | `DESIGN.md` | Rewritten in the same change as the code |
| Rules for changing it | `.github/instructions/*.instructions.md` (scoped by `applyTo`) | Rewritten |
| Why: important decisions, traps, constraints, defects | `docs/knowledge/` (query by concept; do not load the full index) | Appended; maintain only affected facts |
| How-to procedures | `.github/skills/*/SKILL.md` | Versioned with the tooling |
| Review | `.github/agents/e1001-reviewer.agent.md` | Versioned with the rules |
| Issues and change history | Commits | Not edited |

Precedence: `DESIGN.md` wins on behaviour; a live knowledge entry wins over an assumption. If
they disagree, say so and fix the stale one.

## Before changing code

1. Read the owning section of `DESIGN.md` and the scoped instructions for the files you touch.
2. Before substantive functional work, search the feature/concept with `kb.ps1 search`; use
   `related -Path <file>` for key paths as needed. Usually read 1-3 relevant entries.
3. Something that looks wrong may be deliberate: check the knowledge base before calling it a defect.

## After changing code

- Build the affected targets; for any visual change, rebuild the preview and look at the PNG.
- Keep basic native Unity coverage for `src/core/` and each dashboard's `parse.cpp`
  when it exists. Beyond that baseline, add automated tests only for major features
  or changes to major behavior. Routine changes do not need new tests; run relevant
  existing checks.
- Update `DESIGN.md` for meaningful behaviour, contract, or flow changes.
- Record only important, durable, non-obvious lessons (see the knowledge protocol).
