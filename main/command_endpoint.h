#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>

class CommandEndpoint {
public:
    static constexpr size_t kWindowSamples = 1600; // 100 ms at 16 kHz.
    static constexpr unsigned kLowWindows = 20;

    void reset() { *this = CommandEndpoint{}; }

    bool feed(const int16_t* samples, size_t count, bool speech_started) {
        if (ended_) return false;
        if (speech_started && !armed_) {
            armed_ = true;
            window_samples_ = 0;
            window_power_ = 0;
            low_windows_ = 0;
        } else if (!speech_started) {
            armed_ = false;
            low_windows_ = 0;
        }
        for (size_t i = 0; i < count; ++i) {
            const int64_t sample = samples[i];
            window_power_ += static_cast<uint64_t>(sample * sample);
            if (++window_samples_ != kWindowSamples) continue;
            maximum_power_ = std::max(maximum_power_, window_power_);
            // Comparing squared RMS avoids a square root per window.
            if (speech_started && maximum_power_ && window_power_ * 4 < maximum_power_)
                ++low_windows_;
            else
                low_windows_ = 0;
            window_samples_ = 0;
            window_power_ = 0;
            if (low_windows_ == kLowWindows) {
                ended_ = true;
                return true;
            }
        }
        return false;
    }

private:
    uint64_t window_power_{0}, maximum_power_{0};
    size_t window_samples_{0};
    unsigned low_windows_{0};
    bool armed_{false}, ended_{false};
};
