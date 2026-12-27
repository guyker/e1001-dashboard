#pragma once

#include "dashboards/weather/open_meteo.hpp"

namespace hal {

// Requires connected Wi-Fi and a clock set to valid UTC for certificate validation.
dashboards::weather::WeatherTransport weather_https_transport();

}  // namespace hal
