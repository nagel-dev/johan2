#pragma once
#include <algorithm>
#include <cstdint>

inline uint8_t mic_led_band_level(float peak, float threshold, uint8_t activity) {
    const float range = std::max(8000.0f, threshold * 2.0f);
    const auto band = static_cast<uint8_t>(
        std::clamp((peak - threshold / 2.0f) * 255.0f / range, 0.0f, 255.0f));
    return std::min(band, activity);
}
