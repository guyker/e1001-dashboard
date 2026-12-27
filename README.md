# e1001-dashboard

Custom Arduino C++ firmware for the Seeed reTerminal E1001. The first page
shows offline weather, calendar, and system-status sample data. It renders once
at boot and hibernates the panel; the ESP32 itself stays awake for this smoke
test. Wi-Fi, button navigation, and MCU deep sleep are not implemented yet.

AI assistants: start with [AGENTS.md](AGENTS.md); the design is in [DESIGN.md](DESIGN.md).

## Develop on Windows

Open this folder in VS Code with **PlatformIO IDE** installed. Use PlatformIO
Core 6, Python 3 (`py -3`), and a GCC/G++ toolchain such as MinGW-w64 on `PATH`
for the native preview. The PNG conversion uses Pillow (`py -3 -m pip install Pillow`).
The first build fetches the pinned dependencies in [platformio.ini](platformio.ini).

From the repository in PowerShell:

```powershell
.\tools\build.ps1 Preview   # out\dashboard.png (also writes the original PBM)
.\tools\build.ps1 Firmware  # out\e1001-windows.zip
```

You can also use **PlatformIO: Build** for the `e1001` environment to compile
without producing the handoff ZIP. The `preview` environment builds a Windows
executable; the script runs it and converts its exact 1-bit raster to PNG.
Generated files under `.pio` and `out` are ignored by Git.

- [src/dashboard.cpp](src/dashboard.cpp) defines the shared layout and sample
  values. Both environments render the same 800 x 480, 1-bit frame from it.
- [src/firmware.cpp](src/firmware.cpp) handles the UC8179 panel. The target uses
  the XIAO ESP32-S3 board profile with 32 MB flash and OPI PSRAM.
- [src/preview.cpp](src/preview.cpp) writes the native framebuffer as a PBM.
  This previews pixels, not hardware behavior. Use the E1001 to verify
  orientation, refresh timing, ghosting, and power use.

## Flash on the other PC

Transfer `out\e1001-windows.zip` and follow the bundled
[FLASH-WINDOWS.md](FLASH-WINDOWS.md). The ZIP contains the merged image, its
SHA-256 checksum, and instructions. USB flashing is not part of the build.

Hardware references: [Seeed E1001 setup](https://wiki.seeedstudio.com/getting_started_with_reterminal_e1001/),
[panel pins and library](https://wiki.seeedstudio.com/reterminal_e10xx_with_arduino/), and
[microSD wiring](https://wiki.seeedstudio.com/reterminal_e10xx_with_arduino_peripherals/).
Before distributing firmware, review the licenses of its bundled dependencies,
including the [GPL-3.0 Seeed GxEPD2 fork](https://github.com/Seeed-Projects/Seeed_GxEPD2).