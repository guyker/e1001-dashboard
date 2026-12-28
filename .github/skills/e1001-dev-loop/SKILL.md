---
name: e1001-dev-loop
description: >-
  Build, preview, verify, and package the reTerminal E1001 dashboard firmware in this
  repository. Use for "build", "preview", "render the dashboard", "check the layout",
  "package/flash bundle", "regenerate compile commands", PlatformIO errors, or
  deciding what still needs testing on the real device.
---

# E1001 development loop

Run everything from the repository root in PowerShell. No device is attached to this PC:
never run `pio run -t upload`, `pio device monitor`, `esptool write-flash`, or open a COM
port here.

## Commands

| Goal | Command | Output |
|---|---|---|
| Render the dashboards on Windows | `.\tools\build.ps1 Preview` | `out\preview\<id>-<state>.png`, `system-*.png`, overview `out\dashboard.png` |
| Capture a single dashboard | `.\tools\build.ps1 Run weather -State ok` | `out\preview\weather-ok.png` without replacing the overview |
| Build and package the device firmware | `.\tools\build.ps1 Firmware` | `out\e1001-windows.zip` |
| Run native core unit tests | `pio test -e native` | Unity tests for config and scheduling |
| Refresh C++ code intelligence | `.\tools\build.ps1 CompileDb` | `compile_commands.json` (ignored by Git) |
| Compile only, from VS Code | PlatformIO: Build, environment `e1001` or `preview` | `.pio\build\<env>\` |

The first firmware build downloads the Xtensa toolchain and takes several minutes. Run
the targets one after the other, not in parallel: they share `.pio`, and parallel runs
have corrupted the SCons database.

## After a change

1. Changed the UI kit or a dashboard: run `Preview`, then open the affected
   `out\preview\<id>-<state>.png` files at full size with the image viewer tool (the
   `out\dashboard.png` overview is half size) and check text fit, alignment, icon
   placement, and every state against `.github/instructions/ui.instructions.md`.
2. Changed firmware, `platformio.ini`, or anything shared: run `Firmware`. It must end
   with `SUCCESS` and the ZIP; `tools/verify-image.py` refuses an image whose bootloader,
   partition table, or app is not where the E1001 expects it.
3. Report what the preview cannot show: refresh timing, ghosting, button wake, deep sleep
   current, battery, Wi-Fi, and RTC behaviour need the device. List the exact checks the
   user should do on the E1001 after flashing.

## Troubleshooting

| Symptom | Cause and fix |
|---|---|
| `UnicodeEncodeError: 'charmap' codec` from `pio` | Set `$env:PYTHONIOENCODING='utf-8'` (the build script does). |
| `fatal error: clib/u8g2.h` in `preview` | The `preview` environment needs `lib_compat_mode = off`; U8g2 declares Arduino-only architectures. |
| `opening dependency file ... .d: No such file` or `.sconsign` errors | Two builds ran at once. Run them one at a time; delete `.pio\build\<env>` if it persists. |
| Native build cannot find `g++` | Install MinGW-w64 and put its `bin` on `PATH`. |
| LSP reports no `compile_commands.json` | Run `CompileDb`; the language server only finds it when the session starts in this repository. |

## Dependencies

Versions are pinned in `platformio.ini`. To change one, edit it there, rebuild both
environments, compare the preview PNG before and after, and mention the change in the
commit message.
