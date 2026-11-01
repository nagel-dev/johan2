#include "mic_led.h"
#include <cassert>

int main() {
    constexpr float threshold = 500.0f;
    // Large individual peaks must not light the LED when RMS is below threshold.
    assert(mic_led_band_level(50000.0f, threshold, 0) == 0);
    assert(mic_led_band_level(50000.0f, threshold, 3) == 3);
    assert(mic_led_band_level(50000.0f, threshold, 255) == 255);
    assert(mic_led_band_level(0.0f, threshold, 255) == 0);
    assert(mic_led_band_level(250.0f, threshold, 255) == 0);
    assert(mic_led_band_level(4250.0f, threshold, 255) == 127);
    assert(mic_led_band_level(4250.0f, threshold, 30) == 30);
    assert(mic_led_band_level(8250.0f, 4000.0f, 255) == 199);
}
