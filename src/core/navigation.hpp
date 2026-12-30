#pragma once

#include <cstdint>

namespace core {

inline constexpr std::uint32_t kNavigationLingerMs = 3000;
inline constexpr int kSystemPageCount = 2;  // Status and Alerts

class NavigationLinger {
public:
    void begin(std::uint32_t now) {
        started_ = now;
        pending_ = true;
    }

    void cancel() { pending_ = false; }

    bool waiting(std::uint32_t now) const {
        return pending_ && now - started_ < kNavigationLingerMs;
    }

    bool ready(std::uint32_t now) const { return pending_ && !waiting(now); }

private:
    std::uint32_t started_ = 0;
    bool pending_ = false;
};

}  // namespace core
