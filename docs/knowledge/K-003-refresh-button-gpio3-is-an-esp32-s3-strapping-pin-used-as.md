---
id: K-003
kind: constraint
title: "Refresh button GPIO3 is an ESP32-S3 strapping pin used as an ext1 wake source"
area: [firmware, power]
status: active
created: 2026-12-27
reviewed: 2026-12-27
cites:
  - path: DESIGN.md
    symbol: "Wake cycle"
---

**Fact:** The buttons are active low on GPIO3 (Refresh), GPIO4 (Right) and GPIO5 (Left), all RTC-capable, so ext1 "any low" can wake from deep sleep (Seeed and ESPHome E1001 docs). GPIO3 is a strapping pin (JTAG signal source) on the ESP32-S3. Not yet verified on the device.

**Why it matters:** If the strap or the wake configuration misbehaves, holding Refresh at reset could change boot behaviour, or the device could fail to wake from the button. Verify on hardware in phase 3 and record the result here.
