---
name: e1001-dev-loop
description: >-
  Build, preview, verify, and package the reTerminal E1001 dashboard firmware in this
  repository. Use for "build", "preview", "render the dashboard", "check the layout",
  "package/flash bundle", "regenerate compile commands", native Unity tests,
  PlatformIO errors, or deciding what still needs testing on the real device.
---

# E1001 development loop

Run everything from the repository root in PowerShell. Never upload, flash, or open a
serial port from the development workflow. Device operators use the packaged ZIP and
`FLASH-WINDOWS.md` separately.

## Toolchain

- **PowerShell / VS Code:** PowerShell runs `tools/build.ps1`. VS Code with PlatformIO IDE
  (`.vscode/extensions.json`) is the documented editor setup, but isn't required to run
  PlatformIO Core 6 (which uses SCons). The wrapper uses `pio` on `PATH` or falls back to
  `~\.platformio\penv\Scripts\pio.exe`. For direct `pio` commands, use the same executable
  and set `$env:PYTHONIOENCODING = 'utf-8'`.
- **Compilers:** `e1001` uses the Arduino-ESP32 Xtensa toolchain (XIAO ESP32-S3
  profile with 32 MB flash and OPI PSRAM). PlatformIO fetches it on the first build.
  `preview` and `native` use a host GCC/G++ toolchain such as MinGW-w64 on `PATH`.
  `platformio.ini` pins the target platforms and libraries: U8g2 and ArduinoJson are
  shared; Seeed GxEPD2 and Adafruit GFX/BusIO are firmware-only.
- **Python:** PlatformIO runs `tools/embed-weather.py` as a pre-build step in all
  three environments. Edit `config/weather_code_descriptions.json`, not the generated
  `weather_descriptions.inc` under `.pio`. The wrapper uses `py -3` to run
  `tools/preview-png.py` (Pillow required) or `tools/verify-image.py` (standard library).
- **Packaging:** PowerShell creates the SHA-256 file and ZIP after image verification.
  The operator uses Espressif's `esptool` separately; see `FLASH-WINDOWS.md`.
- **Git / generated files:** inspect source changes with Git. Do not commit `.pio`,
  `out`, `compile_commands.json`, or `config/device.json`.
- **Review / project knowledge:** use the `e1001-reviewer` checks and the
  `kb.ps1` workflow in `.github/instructions/knowledge-protocol.instructions.md`.
  These are not build dependencies.

## Commands

| Goal | Command | Output |
|---|---|---|
| Render the dashboards on Windows | `.\tools\build.ps1 Run` (alias `Preview`) | `out\preview\<id>-<state>.png`, `system-*.png`, overview `out\dashboard.png` |
| Capture a single dashboard | `.\tools\build.ps1 Run weather -State ok` | `out\preview\weather-ok.png` without replacing the overview |
| Build and package the device firmware | `.\tools\build.ps1 Build` (alias `Firmware`) | `out\e1001-windows.zip`; never flashes |
| Run existing native unit tests | `.\tools\build.ps1 Test`, or `pio test -e native -f test_open_meteo` for one suite | Unity results for config, scheduling, Open-Meteo, weather mapping, page status, and SHT4x; no board or live network required |
| Test, build, and render in sequence | `.\tools\build.ps1 Check` | All of the above |
| Validate configuration | `.\tools\build.ps1 Config-Check [-ConfigPath config\device.example.json]` | Parser result without printing values |
| Compare a dashboard against a baseline | `.\tools\build.ps1 Diff-Preview weather -Baseline out\weather-before.png` | `out\preview\weather-ok-diff.png` |
| Refresh C++ code intelligence | `.\tools\build.ps1 CompileDb` | `compile_commands.json` for the `e1001` target (ignored by Git) |
| Compile only, from VS Code | PlatformIO: Build, environment `e1001` or `preview` | `.pio\build\<env>\` |

Run builds, tests, and `CompileDb` one at a time in a checkout: they share `.pio`,
and parallel builds have corrupted the SCons database.

## After a change

1. Changed the UI kit or dashboard pixels: run `Preview`, then open the affected
   `out\preview\<id>-<state>.png` files at full size with the image viewer tool (the
   `out\dashboard.png` overview is half size) and check text fit, alignment, icon
   placement, and every state against `.github/instructions/ui.instructions.md`.
2. Changed firmware, `platformio.ini`, or anything shared: run `Firmware`. It must end
   with `SUCCESS` and the ZIP; `tools/verify-image.py` refuses an image whose bootloader,
   partition table, or app is not where the E1001 expects it. The ZIP contains the
   merged firmware, checksum, and flashing guide, plus `e1001-config.bin` (LittleFS,
   contains Wi-Fi credentials) only when `config\device.json` exists.
3. Run relevant existing Unity suites for portable behavior changes. Keep the basic
   native coverage described in `AGENTS.md`; add tests beyond it only for major
   functionality. Prefer builds and preview inspection for routine edits. Regenerate
   `CompileDb` when build flags or source membership change and editor diagnostics
   need refreshing.
4. List hardware checks that apply to the changed behavior. The preview does not validate
   refresh timing, ghosting, button wake, deep-sleep current, battery, Wi-Fi, or RTC.
   Do not claim checks for functionality the current firmware does not implement.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `UnicodeEncodeError: 'charmap' codec` from `pio` | Set `$env:PYTHONIOENCODING='utf-8'` (the build script does). |
| `fatal error: clib/u8g2.h` in `preview` or `native` | Keep `lib_compat_mode = off` for the host targets; U8g2 declares Arduino-only architectures. |
| `opening dependency file ... .d: No such file` or `.sconsign` errors | Two builds ran at once. Run them one at a time; delete `.pio\build\<env>` if it persists. |
| Native build cannot find `g++` | Install MinGW-w64 and put its `bin` on `PATH`. |
| PlatformIO warns about multiple Core versions | Check which `pio` the wrapper resolves before troubleshooting the build. |
| C++ language server can't resolve device includes | Run `CompileDb`; open the repository root or point the editor at the generated database. |

## Dependencies

To change a pin in `platformio.ini`, rebuild the firmware and preview, run any affected
native suites, and compare the preview PNGs if the change could affect pixels.

## Optional later tooling

- **CI:** GitHub Actions could run the existing build entry points and selected native
  suites on a Windows runner. No CI workflow is currently configured; keep flashing
  outside CI and run PlatformIO commands sequentially within a checkout.
- **Static analysis and editor support:** PlatformIO Check or clang-tidy could help with
  a focused C++ audit; clangd can use the device compile database. None is required by
  the current build.
- **Integration:** defer a local sample server to the server roadmap in `DESIGN.md`. For wake/sleep and battery work, plan physical
  measurements on the E1001 rather than using a preview or simulator as proof.
