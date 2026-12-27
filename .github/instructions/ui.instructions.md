---
applyTo: "src/dashboard.cpp,include/dashboard.hpp,src/ui/**,include/ui/**,src/dashboards/**,include/dashboards/**"
---

# E-paper UI rules

The panel is 800 x 480, 1-bit black and white, about 125 pixels per inch, viewed from
roughly an arm's length. It refreshes in seconds, not milliseconds. Design for a calm,
modern, glanceable screen.

## Layout

- Use the shared grid: 24 px outer margin, 16 px gap between cards, 8 px spacing steps.
- Every dashboard uses the shared top bar; dashboards draw only inside the content area
  below it.
- One primary value per card, with a short uppercase label above and a detail line
  below. Keep three to six cards per dashboard.
- Align to the grid; no element closer than 8 px to another unless it belongs to it.

## Type and icons

- Fonts: U8g2 Helvetica (`helvB*`, `helvR*`, 8 to 24 px) for text. Use 12 px minimum
  for detail text, 14 to 18 px for body, 24 px for primary text values. For large
  numbers (temperatures, times, counts) use Logisoso (`u8g2_font_logisoso<size>_tn`,
  up to 92 px) or Free Universal Bold (`u8g2_font_fub<size>_tr`, up to 42 px).
- Icons: U8g2 Open Iconic fonts (`u8g2_font_open_iconic_<set>_<n>x_t`), where 1x, 2x,
  4x, 6x, and 8x are 8, 16, 32, 48, and 64 px. Sets include `weather`, `embedded`
  (battery, Wi-Fi, power), `app`, `thing`, `check`, and `arrow`. Pair every icon with a
  label or value; an icon alone must not carry meaning.
- Use `_tr` (transparent, reduced) fonts to save flash unless a glyph is missing.
- Text must fit: clip to the card or shorten it. Never let text run outside its card.

## Contrast and states

- Black on white by default; use white-on-black only for the top bar and for one
  emphasised element per screen.
- No dithered or grey text. 4-level grey is allowed only for large static images.
- Show state, not blanks: every data card needs loading, stale (data age), and error
  states that still look intentional.
- Show units and the data time ("Updated 09:15") so stale data is obvious.

## Verify

Rebuild with `.\tools\build.ps1 Preview` and look at `out\dashboard.png` after every visual
change. Check text fits, alignment, and spacing. The preview matches the device pixels but
not refresh artefacts or ghosting.
