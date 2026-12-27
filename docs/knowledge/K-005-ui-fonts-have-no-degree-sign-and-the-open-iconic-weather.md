---
id: K-005
kind: constraint
title: "UI fonts have no degree sign and the Open Iconic weather set has only six glyphs"
area: [rendering, dashboards]
status: active
created: 2026-12-27
reviewed: 2026-12-27
cites:
  - path: src/ui/widgets.hpp
    symbol: draw_temperature
  - path: src/ui/icons.hpp
    symbol: kCatalog
---

**Fact:** The U8g2 `_tr` fonts used for text and the Logisoso `_tn` number fonts cover ASCII only, so `"21°C"` cannot be drawn as a string; `ui::draw_temperature` and `StatCard::degree` draw the degree as a 2 px ring. `u8g2_font_open_iconic_weather_*` contains only cloud (0x40), partly cloudy (0x41), moon (0x42), rain (0x43), star (0x44), and sun (0x45); the weather view maps fog to cloud, drizzle and snow to rain, and thunder to the embedded bolt (0x43), with the condition text carrying the difference. Codes were read from a rendered glyph sheet; `out/preview/system-icons.png` shows every named icon.

**Why it matters:** A `°` in a string silently draws nothing (or a wrong glyph with a `_tf` font and `DrawStr`), and an assumed snow or fog glyph code draws a different icon. Switching to `_tf` fonts to get `°` costs flash for every size and needs UTF-8 drawing.

**Rejected:** `_tf` (full Latin-1) fonts with `u8g2_DrawUTF8` for the degree sign (larger flash use, two text paths). Custom bitmap weather icons (more assets to maintain; can be added later as a separate icon set if the six glyphs prove too coarse).
