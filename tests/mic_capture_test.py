"""Exercise the actual capture loop's pause/resume branches with fake I2S."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "main/audio_output.cpp").read_text()
start = source.index("    while (true) {", source.index("void AudioOutput::microphone_task("))
transition = source[start:source.index("        size_t bytes = 0;", start)]
harness = r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#define CONFIG_JOHAN2_MIC_HIGHPASS_HZ 100
#define ESP_ERROR_CHECK(x) assert((x) == 0)
#define ESP_LOGI(...) ((void)0)
#define pdMS_TO_TICKS(x) (x)
static const char* TAG = "test";
static int enables, disables, resets, queue_resets, denoise_resets, sleeps;
static int64_t now = 100;
int64_t esp_timer_get_time() { return now; }
int i2s_channel_enable(int) { ++enables; return 0; }
int i2s_channel_disable(int) { ++disables; return 0; }
void xQueueReset(int) { ++queue_resets; }
struct Paused {};
void vTaskDelay(int ticks) { assert(ticks == 20); ++sleeps; throw Paused{}; }
struct MicPcm { explicit MicPcm(int) {} };
struct Assist { bool wanted = false; bool microphone_needed() { return wanted; } };
struct Audio {
    Assist* assist_ = nullptr;
    std::atomic<bool> source_streaming_{false}, microphone_running_{false};
    std::atomic<int64_t> intercom_deadline_us_{0};
    int mic_rx_ = 1, microphone_queue_ = 2, reference_queue_ = 3;
};
struct Aec { void reset_capture() { ++resets; } };
struct Denoiser { void reset() { ++denoise_resets; } };
void step(Audio& self) {
    MicPcm converter(100);
    [[maybe_unused]] Aec aec;
    [[maybe_unused]] Denoiser denoiser;
    [[maybe_unused]] bool have_pending_microphone = true;
    [[maybe_unused]] unsigned previous_sequence = 50, aec_processing_us = 100;
    try {
'''
ending = r'''
        // The remainder would read/process the next block. Stop here in tests.
        break;
    }
    } catch (const Paused&) {}
}
int main() {
    Audio a;
    Assist assist;
    a.assist_ = &assist;
    step(a);
    assert(!a.microphone_running_ && enables == 0 && disables == 0);
    assist.wanted = true;
    step(a);
    assert(a.microphone_running_ && enables == 1);
    step(a);
    assert(enables == 1); // No per-frame restarts.
    assist.wanted = false;
    step(a);
    step(a);
    assert(!a.microphone_running_ && disables == 1);
    a.source_streaming_ = true;
    step(a);
    assert(enables == 1); // Unarmed intercom cannot enable capture.
    a.intercom_deadline_us_ = now + 10;
    step(a);
    assert(a.microphone_running_ && enables == 2);
    now += 10;
    step(a);
    assert(!a.microphone_running_ && disables == 2); // Hold expired.
    assist.wanted = true;
    step(a);
    assert(enables == 3 && a.microphone_running_);
    a.assist_ = nullptr;
    a.source_streaming_ = false;
    step(a);
    assert(disables == 3);
#if CONFIG_JOHAN2_MIC_AEC
    assert(resets == 3 && queue_resets == 6);
#else
    assert(resets == 0 && queue_resets == 0);
#endif
#if CONFIG_JOHAN2_MIC_PROFILE_DENOISE
    assert(denoise_resets == 3);
#else
    assert(denoise_resets == 0);
#endif
    assert(sleeps == 6);
}
'''
with tempfile.TemporaryDirectory(prefix="johan2-mic-capture-") as directory:
    for aec in (0, 1):
        for denoise in (0, 1):
            binary = Path(directory) / f"capture-{aec}-{denoise}"
            subprocess.run(
                ["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
                 "-Wno-unused-variable", f"-DCONFIG_JOHAN2_MIC_AEC={aec}",
                 f"-DCONFIG_JOHAN2_MIC_PROFILE_DENOISE={denoise}",
                 "-x", "c++", "-", "-o", str(binary)],
                input=harness + transition + ending, text=True, check=True,
            )
            subprocess.run([str(binary)], check=True)
print("Capture pause/resume passed: Assist, intercom expiry, AEC and denoiser variants")
