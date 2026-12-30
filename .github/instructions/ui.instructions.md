---
applyTo: "src/ui/**,src/dashboards/**,src/core/screen.*"
---

# E-paper UI rules

The panel is 800 x 480, 1-bit black and white, about 125 pixels per inch, viewed from
roughly an arm's length. It refreshes in seconds, not milliseconds. Design for a calm,
modern, glanceable screen.

## Layout

- Use the tokens in `src/ui/style.hpp` (16 px margin and gap, 8 px steps, 10 px card
  radius, 2 px card border); never hard-code a different grid in a dashboard.
- Every dashboard uses the shared top bar; dashboards draw only inside the content canvas
  they receive (768 x 400, origin at its top-left), which clips everything else.
- Split areas with `ui::column`, `ui::row`, and `ui::take_top/take_left` from
  `src/ui/geometry.hpp` instead of computing offsets by hand.
- Build cards from `src/ui/widgets.hpp`: `draw_stat_card` (icon + uppercase label, one
  primary value with unit, one detail line), `draw_card_frame` + `draw_card_header` for
  custom cards. One primary value per card; three to six cards per dashboard.
- Align to the grid; no element closer than 8 px to another unless it belongs to it.

## Type and icons

- Use the font roles in `ui::font` (`src/ui/style.hpp`): `kCaption` (12 px, minimum),
  `kLabel`, `kBody`/`kBodyBold` (14 px), `kTitle` (18 px), `kValue` (24 px), and
  `kNumberS/M/L/Xl` (Logisoso 32/46/62/92 px, digits and `: . , - +` only). Add a role
  there rather than naming a U8g2 font in a dashboard.
- Fonts: U8g2 Helvetica (`helvB*`, `helvR*`, 8 to 24 px) for text. Use 12 px minimum
  for detail text, 14 to 18 px for body, 24 px for primary text values. For large
  numbers (temperatures, times, counts) use Logisoso (`u8g2_font_logisoso<size>_tn`,
  up to 92 px) or Free Universal Bold (`u8g2_font_fub<size>_tr`, up to 42 px).
- Icons: U8g2 Open Iconic fonts, where 1x, 2x, 4x, 6x, and 8x are 8, 16, 32, 48, and
  64 px. Use `ui::icon::make(Set, code, scale)` with the named codes in
  `src/ui/icons.hpp`; to add one, find its code in the U8g2 font, add a constant and a
  `kCatalog` entry, and check `out\preview\system-icons.png`. Pair every icon with a
  label or value; an icon alone must not carry meaning.
- The `_tr` fonts have no degree sign (ASCII only). Draw temperatures with
  `ui::draw_temperature` or `StatCard::degree`, which draw the ring.
- The weather set has only cloud, partly cloudy, moon, rain, star, and sun; snow, fog,
  and thunder reuse the nearest glyph (thunder uses the embedded bolt) and rely on the
  text label.
- Use `_tr` (transparent, reduced) fonts to save flash unless a glyph is missing.
- Text must fit: use `Canvas::text_fit`, which shortens with "...". Never let text run
  outside its card.

## Contrast and states

- Black on white by default; use white-on-black only for the top bar and for one
  emphasised element per screen.
- No dithered or grey text. 4-level grey is allowed only for large static images.
- Show state, not blanks. The framework handles data states: stale and failed data are
  flagged in the top bar, and a dashboard without data gets the standard error panel. A
  view only has to draw a valid model, including empty lists and missing sensors.
- Show units and data age ("Updated 5m"); show unknown age explicitly when time is unreliable.

## Verify

Rebuild with `.\tools\build.ps1 Preview` after every visual change and look at
`out\preview\<id>-<state>.png` (full size) for each state, and `out\dashboard.png` for the
overview. Check text fits, alignment, and spacing. The preview matches the device pixels
but not refresh artefacts or ghosting.
