# e1001-dashboard

Custom Arduino C++ firmware for the Seeed reTerminal E1001: several dashboards
(clock, weather, ...) with a shared top bar, switched with the Left and Right
buttons. Current state (phases 1 and 2 of [DESIGN.md](DESIGN.md)): the dashboards show
sample data; Left/Right switch pages and Refresh redraws while the device stays
awake. The portable config parser, schedule calculator, and standalone Open-Meteo client
are implemented, but the demo does not load configuration, schedule refreshes, or fetch
live data. Wi-Fi setup and deep sleep come in later phases.

AI assistants: start with [AGENTS.md](AGENTS.md); the design is in [DESIGN.md](DESIGN.md).

## Develop on Windows

Open this folder in VS Code with **PlatformIO IDE** installed. Use PlatformIO
Core 6, Python 3 (`py -3`), and a GCC/G++ toolchain such as MinGW-w64 on `PATH`
for the native preview. The PNG conversion uses Pillow (`py -3 -m pip install Pillow`).
The first build fetches the pinned dependencies in [platformio.ini](platformio.ini).

From the repository in PowerShell:

```powershell
.\tools\build.ps1 Preview   # out\preview\<dashboard>-<state>.png + out\dashboard.png overview
.\tools\build.ps1 Firmware  # out\e1001-windows.zip
pio test -e native          # native Unity tests for config, scheduling, and Open-Meteo
```

You can also use **PlatformIO: Build** for the `e1001` environment to compile
without producing the handoff ZIP. The `preview` environment builds a Windows
executable; the script runs it and converts its exact 1-bit rasters to PNG.
Generated files under `.pio` and `out` are ignored by Git.

- [src/ui](src/ui) is the shared UI kit (top bar, cards, icons) and
  [src/dashboards](src/dashboards) holds one folder per dashboard. Both
  environments render the same 800 x 480, 1-bit frames from them.
- [src/firmware.cpp](src/firmware.cpp) handles the UC8179 panel and buttons. The
  target uses the XIAO ESP32-S3 board profile with 32 MB flash and OPI PSRAM.
- [src/preview.cpp](src/preview.cpp) renders every dashboard in every state
  (ok, stale, failed, error, low battery). This previews pixels, not hardware
  behaviour. Use the E1001 to verify orientation, refresh timing, ghosting, and
  power use.

## Flash the packaged firmware

Transfer `out\e1001-windows.zip` and follow the bundled
[FLASH-WINDOWS.md](FLASH-WINDOWS.md). The ZIP contains the merged image, its
SHA-256 checksum, and instructions. USB flashing is not part of the build.

Hardware references: [Seeed E1001 setup](https://wiki.seeedstudio.com/getting_started_with_reterminal_e1001/),
[panel pins and library](https://wiki.seeedstudio.com/reterminal_e10xx_with_arduino/), and
[microSD wiring](https://wiki.seeedstudio.com/reterminal_e10xx_with_arduino_peripherals/).
Before distributing firmware, review the licenses of its bundled dependencies,
including the [GPL-3.0 Seeed GxEPD2 fork](https://github.com/Seeed-Projects/Seeed_GxEPD2).