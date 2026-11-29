#include "audio_mix.h"
#include <cassert>
#include <iostream>

int main() {
    for (int gain = 0; gain <= 100; ++gain) {
        for (int sample : {-32768, -30000, -500, 0, 500, 30000, 32767}) {
            assert(audio_mix::music_sample(sample, gain, false) == sample * gain / 400);
            assert(audio_mix::music_sample(sample, gain, true) == sample * gain / 800);
            assert(audio_mix::half_output(audio_mix::half_output(audio_mix::music_sample(sample, gain, false))) ==
                   sample * gain / 1600);
            assert(audio_mix::half_output(audio_mix::half_output(audio_mix::music_sample(sample, gain, true))) ==
                   sample * gain / 3200);
        }
    }
    // Quiet player volumes still retain music underneath an announcement.
    for (int gain = 1; gain <= 5; ++gain) {
        assert(audio_mix::music_sample(30000, gain, true) > 0);
        assert(audio_mix::music_sample(-30000, gain, true) < 0);
    }
    assert(audio_mix::music_sample(30000, 5, true) == 187); // Ducking keeps fractional player settings.
    assert(audio_mix::music_sample(30000, 8, true) == 300);
    assert(audio_mix::music_sample(30000, 8, false) == 600); // Full volume returns without restarting music.
    assert(audio_mix::music_sample(30000, 0, true) == 0); // Explicit music mute remains respected.
    assert(audio_mix::add(30000, 30000) == 32767);
    assert(audio_mix::add(-30000, -30000) == -32768);
    assert(audio_mix::add(30000, -30000) == 0);
    assert(audio_mix::add(1200, 12000) == 13200);
    assert(audio_mix::amplify(1000, 3) == 3000);
    assert(audio_mix::amplify(-1000, 3) == -3000);
    assert(audio_mix::amplify(20000, 3) == 32767); // Loud intercom speech clips instead of wrapping.
    assert(audio_mix::amplify(-20000, 3) == -32768);
    for (int music : {-32768, -30000, -501, 0, 501, 30000, 32767}) {
        for (int speech : {-32768, -30000, -501, 0, 501, 30000, 32767}) {
            const auto actual = audio_mix::add_half_output(audio_mix::half_output(music), audio_mix::half_output(speech));
            const auto expected = audio_mix::half_output(audio_mix::add(music, speech));
            assert(actual >= -16384 && actual <= 16383);
            assert(std::abs(actual - expected) <= 1);
        }
    }
    std::cout << "Audio mix tests passed\n";
}
