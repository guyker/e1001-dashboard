---
id: K-002
kind: decision
title: "Configuration and secrets live in a git-ignored JSON packed into a LittleFS image"
area: [firmware, tooling]
status: active
created: 2026-12-27
reviewed: 2026-12-27
cites:
  - path: DESIGN.md
    symbol: Configuration
---

**Fact:** Wi-Fi credentials, schedule, dashboard order/enablement and per-dashboard settings come from `config/device.json` (git-ignored; `config/device.example.json` is the tracked template). The build packs it into a LittleFS image for the `spiffs` partition at 0x1910000, flashed separately from the app; a microSD `config.json` may replace it later.

**Why it matters:** Putting secrets in source or `platformio.ini` would commit them to Git, and compile-time settings would force a rebuild for every schedule change. The generated image and ZIP contain secrets, so they must stay out of Git (`out/` is ignored).

**Rejected:** Compile-time header plus secrets file (rebuild per change). Captive Wi-Fi setup portal (more code and power; possible later).
