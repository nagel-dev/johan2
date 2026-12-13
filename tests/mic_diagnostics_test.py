"""Exercise recording time-out and reuse with the firmware's capture handler."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[1]
source = (root / "main/mic_diagnostics.cpp").read_text()
handler = source[source.index("constexpr size_t SAMPLE_COUNT"):source.index("    double squares = 0;")]
feed = source[source.index("void mic_diagnostics::feed("):source.index("void mic_diagnostics::aec_status(")]
fixture = r"""
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <mutex>
#include "mic_diagnostics.h"

using esp_err_t = int;
struct httpd_req_t { void* user_ctx = nullptr; };
constexpr int MALLOC_CAP_SPIRAM = 1, MALLOC_CAP_8BIT = 2;
constexpr int HTTPD_500_INTERNAL_SERVER_ERROR = 500, HTTPD_400_BAD_REQUEST = 400, ESP_OK = 0;
static int64_t clock_us = 0;
static unsigned blocks = 0;
static int16_t marker = 0;
static unsigned block_limit = 0;
static int64_t esp_timer_get_time() { return clock_us; }
static int pdMS_TO_TICKS(int milliseconds) { return milliseconds; }
static void vTaskDelay(int ticks);
static void httpd_resp_set_status(httpd_req_t*, const char*) {}
static int httpd_resp_sendstr(httpd_req_t*, const char*) { return 503; }
static int httpd_resp_send_err(httpd_req_t*, int status, const char*) { return status; }
static void* heap_caps_malloc(size_t size, int) { return std::malloc(size); }
static size_t httpd_req_get_url_query_len(httpd_req_t*) { return 0; }
static int httpd_req_get_url_query_str(httpd_req_t*, char*, size_t) { return -1; }
static int httpd_query_key_value(const char*, const char*, char*, size_t) { return -1; }
"""
checks = r"""
static void vTaskDelay(int ticks) {
    clock_us += ticks * 1000;
    if (blocks < block_limit) {
        int16_t pcm[256];
        std::fill_n(pcm, 256, marker);
        mic_diagnostics::feed(nullptr, pcm, 256, false);
        ++blocks;
    }
}

int main() {
    httpd_req_t request;
    for (unsigned limit : {0u, 1u}) {
        block_limit = limit;
        marker = 23;
        assert(record(&request) == 500 && state.load() == Idle);
        assert(blocks == limit);
        assert(std::all_of(buffer, buffer + BUFFER_BYTES, [](uint8_t b) { return b == 0; }));
    }
    const auto previous_count = captured;
    mic_diagnostics::feed(nullptr, &marker, 1, false);
    assert(captured == previous_count); // A cancelled recording stops accepting audio.

    blocks = 0;
    block_limit = 1000;
    marker = 42;
    assert(record(&request) == ESP_OK && state.load() == Ready);
    assert(captured == SAMPLE_COUNT);
    const auto* pcm = reinterpret_cast<const int16_t*>(buffer);
    assert(std::all_of(pcm, pcm + captured, [](int16_t sample) { return sample == 42; }));
    std::free(buffer);
    std::cout << "Microphone diagnostics time-out, buffer erase and recording retry passed\n";
}
"""

with tempfile.TemporaryDirectory(prefix="johan2-mic-diagnostics-test-") as directory:
    binary = Path(directory) / "mic_diagnostics"
    # Stop at Ready. The WAV response is independent of buffer ownership and time-out handling.
    subprocess.run(
        ["c++", "-std=c++17", "-fsanitize=address,undefined", "-I", str(root / "main"),
         "-x", "c++", "-", "-o", str(binary)],
        input=fixture + handler + "return ESP_OK;\n}\n" + feed + checks, text=True, check=True,
    )
    subprocess.run([str(binary)], check=True)
