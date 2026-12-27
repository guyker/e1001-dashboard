#pragma once

#include <array>
#include <cstdint>

namespace dashboard {

constexpr int kWidth = 800;
constexpr int kHeight = 480;
constexpr int kBytesPerRow = kWidth / 8;

// Row-major, MSB first: 1 = black, as in a PBM raster.
using Frame = std::array<std::uint8_t, kBytesPerRow * kHeight>;

struct DashboardData {
    const char* temperature;
    const char* forecast;
    const char* next_event;
    const char* event_detail;
    const char* system_status;
    const char* system_detail;
};

extern const DashboardData kSampleData;

void render(const DashboardData& data, Frame& frame);

}  // namespace dashboard
