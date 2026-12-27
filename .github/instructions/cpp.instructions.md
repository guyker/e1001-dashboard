---
applyTo: "**/*.cpp,**/*.hpp,**/*.h"
---

# C++ conventions

Use C++17 (the ESP32 Arduino toolchain and the native GCC both support it). Follow the C++
Core Guidelines; keep code small and explicit so an AI or a new developer can change one
part without reading the rest.

## Naming

| Kind | Style | Example |
|---|---|---|
| Types, structs, enums | `PascalCase` | `DashboardData`, `Frame` |
| Functions, methods, locals, parameters, struct fields | `lower_snake_case` | `render`, `next_event` |
| Class data members | `lower_snake_case_` | `refresh_count_` |
| Constants and `constexpr` values | `kPascalCase` | `kWidth`, `kEpdBusy` |
| Namespaces | `lower_snake_case` | `dashboard` |
| Files | `lower_snake_case.cpp` / `.hpp` | `top_bar.cpp` |

## Rules

- No exceptions and no RTTI in code that runs on the device. Report expected failures
  (network down, bad data, sensor missing) through return values such as `bool`, an enum
  status, or `std::optional`, and handle every returned status.
- No heap allocation after start-up in the refresh path. Prefer fixed-size buffers,
  `std::array`, and static storage. Large buffers (frames, images) belong in PSRAM and
  must be allocated once.
- Keep platform-independent code free of `Arduino.h`, ESP-IDF, and global state so it
  builds in the `preview` environment.
- Name magic numbers. Pixel positions in layout code may stay literal when they come from
  a named layout grid nearby.
- Comment why, not what. No comments that restate the code.
- One responsibility per file. Prefer adding a file over growing an unrelated one.
