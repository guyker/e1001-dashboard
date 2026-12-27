# Design

Status: starter. One hard-coded dashboard renders once at boot. The multi-dashboard
infrastructure (scheduling, sleep, buttons, shared top bar) is being designed; this file
will be rewritten with it.

## Current structure

```text
dashboard::render(data, frame)      platform-independent, U8g2 drawing into an 800 x 480 1-bit frame
        |                                   |
src/firmware.cpp (ESP32-S3)          src/preview.cpp (Windows)
  writes frame to UC8179 panel         writes frame as PBM -> PNG
```

- **One renderer, two hosts.** `src/dashboard.cpp` uses only the C core of U8g2 and the
  standard library, so the same code compiles for the ESP32-S3 (`e1001` environment) and
  for Windows (`preview` environment). Anything that touches hardware, Arduino APIs, or the
  network must stay out of the renderer.
- **Frame contract.** `dashboard::Frame` is row-major, 100 bytes per row, MSB first, and
  `1 = black` (PBM convention). The UC8179 expects `0 = black`, so the firmware sends it
  inverted. Both hosts read this one buffer; never draw separately per host.
- **Firmware cycle.** Deselect the microSD card (it shares the SPI bus), initialise the
  panel on HSPI, render, full refresh, hibernate the panel. The ESP32 itself stays awake;
  deep sleep is not implemented yet.
- **Build outputs.** The firmware build produces a merged image (bootloader 0x0, partition
  table 0x8000, OTA data 0xE000, app 0x10000) using the 32 MB `default_32MB.csv` layout.
  `tools/verify-image.py` checks the image before it is packaged.
