# e1001-dashboard

Custom Arduino C++ firmware for the Seeed reTerminal E1001: several dashboards
(clock, weather, ...) with a shared top bar, switched with the Left and Right
buttons. Current state (see [DESIGN.md](DESIGN.md)): the firmware loads
`config/device.json` from its LittleFS image, connects to Wi-Fi, sets the clock by NTP,
and shows live Open-Meteo weather on its schedule; Left/Right switch pages and Refresh
fetches now. The clock dashboard reads the onboard SHT4x temperature/humidity sensor.
The firmware caches last-good readings and supports opt-in deep sleep. Status shows
battery voltage, not charge percentage. Battery policy and the server data source are pending.

AI assistants: start with [AGENTS.md](AGENTS.md); the design is in [DESIGN.md](DESIGN.md).

## Develop on Windows

Open this folder in VS Code with **PlatformIO IDE** installed. Use PlatformIO
Core 6, Python 3 (`py -3`), and a GCC/G++ toolchain such as MinGW-w64 on `PATH`
for the native preview. The PNG conversion uses Pillow (`py -3 -m pip install Pillow`).
The first build fetches the pinned dependencies in [platformio.ini](platformio.ini).

From the repository in PowerShell:

```powershell
.\tools\build.ps1 Build                          # out\e1001-windows.zip; never flashes
.\tools\build.ps1 Run                            # all preview states + out\dashboard.png
.\tools\build.ps1 Run weather                    # out\preview\weather-ok.png
.\tools\build.ps1 Run clock -State failed        # out\preview\clock-failed.png
.\tools\build.ps1 Test                           # native tests
.\tools\build.ps1 Check                          # Test, Build and Run in sequence
.\tools\build.ps1 Config-Check                   # validates config\device.json
.\tools\build.ps1 Diff-Preview weather -Baseline out\weather-before.png
```

The same actions are available in VS Code under **Tasks: Run Task** (`E1001:`).
`Firmware`, `Preview`, and `CompileDb` still work. Preview images use deterministic
sample data, not live weather or sensor readings. To compare pixels, save a baseline
PNG outside `out\preview` before editing, then run `Diff-Preview` with the same
dashboard and state. It writes `<dashboard>-<state>-diff.png` under `out\preview`.
Use `Config-Check -ConfigPath config\device.example.json` to check the template
instead of the local device settings.

Before building firmware for a device, copy `config\device.example.json` to
`config\device.json` (git-ignored) and set your Wi-Fi, time zone, and weather
location. The bundle's `e1001-config.bin` contains the Wi-Fi password.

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