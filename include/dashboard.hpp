#pragma once

#include <array>
#include <cstdint>

namespace dashboard {

constexpr int width = 800;
constexpr int height = 480;
constexpr int bytesPerRow = width / 8;

// Row-major, MSB first: 1 = black, as in a PBM raster.
using Frame = std::array<std::uint8_t, bytesPerRow * height>;

struct DashboardData {
    const char* temperature;
    const char* forecast;
    const char* nextEvent;
    const char* eventDetail;
    const char* systemStatus;
    const char* systemDetail;
};

extern const DashboardData sampleData;

void render(const DashboardData& data, Frame& frame);

}  // namespace dashboard
