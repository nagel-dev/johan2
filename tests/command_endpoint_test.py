#!/usr/bin/env python3
"""Exercise the actual microphone drain, endpoint and audio-EOF sender on a host."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main/assist_client.cpp").read_text()


def block(marker):
    start = SOURCE.index(marker)
    opening = SOURCE.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (SOURCE[end] == "{") - (SOURCE[end] == "}")
        end += 1
    return SOURCE[start:end]


HARNESS = r'''
#include "assist_protocol.h"
#include "command_endpoint.h"
#include "listening_cue.h"
#include <algorithm>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <deque>
#include <vector>
#define ESP_LOGI(...) do {} while (0)
#define ESP_LOGW(...) do {} while (0)
#define ESP_LOGE(...) do {} while (0)
#define pdMS_TO_TICKS(x) (x)
using Packet = std::vector<uint8_t>;
struct Frame { uint16_t count; int16_t samples[256]; };
std::deque<Frame> queue;
std::vector<Packet> packets;
bool fail_data = false, fail_eof = false;
int64_t clock_us = 1000000;
int64_t esp_timer_get_time() { return clock_us; }
int esp_websocket_client_send_bin(int, const char* data, int length, int) {
    packets.emplace_back(data, data + length);
    return (length == 1 ? fail_eof : fail_data) ? -1 : length;
}
int xQueueReceive(int, void* out, int) {
    if (queue.empty()) return 0;
    *static_cast<Frame*>(out) = queue.front();
    queue.pop_front();
    return 1;
}
void xQueueReset(int) { queue.clear(); }
constexpr int pdTRUE = 1;
struct AssistClient {
    static constexpr size_t SAMPLES = 256;
    using Audio = Frame;
    AssistProtocol protocol_;
    CommandEndpoint endpoint_;
    ListeningCueGate cue_;
    int endpoint_run_ = -1, socket_ = 0, audio_queue_ = 0, end_cues = 0;
    std::atomic<bool> accepting_{true}, command_active_{true}, transport_failed_{false};
    const char* assist_state_ = "listening";
    int64_t wake_tail_until_ = 0, run_deadline_ = 0;
    bool send_audio(const int16_t* samples, size_t count);
    bool send_capture_audio(const int16_t* samples, size_t count);
    void publish_state(const char* state) { assist_state_ = state; }
    void request_listening_cue(bool ending) {
        assert(ending);
        if (cue_.request(protocol_.run_id, clock_us, 0, ending)) ++end_cues;
    }
    void drain() { Audio block; @DRAIN@ }
};
@SEND@
@CAPTURE@
void event(AssistClient& c, const char* kind) {
    const auto text = std::string("{\"id\":") + std::to_string(c.protocol_.run_id) +
        ",\"type\":\"event\",\"event\":{\"type\":\"" + kind +
        "\",\"data\":{\"runner_data\":{\"stt_binary_handler_id\":9}}}}";
    c.protocol_.receive(text.c_str());
}
void prepare(AssistClient& c, bool speech = true) {
    queue.clear(); packets.clear(); fail_data = fail_eof = false;
    c.protocol_.begin("", true, nullptr, true);
    event(c, "run-start");
    event(c, "stt-start");
    if (speech) event(c, "stt-vad-start");
    c.accepting_.store(true);
    c.assist_state_ = "listening";
}
bool feed(AssistClient& c, int16_t level, size_t count) {
    while (count) {
        Frame f{};
        f.count = std::min(count, size_t{256});
        std::fill_n(f.samples, f.count, level);
        queue.push_back(f);
        c.drain();
        if (c.transport_failed_.load()) return false;
        count -= f.count;
    }
    return true;
}
size_t eof_count() {
    return std::count_if(packets.begin(), packets.end(), [](const Packet& p) { return p.size() == 1; });
}
int main() {
    AssistClient c;
    prepare(c);
    c.cue_.playing = true;
    assert(feed(c, 32767, 1600));
    assert(packets.empty()); // Cue audio must not establish the maximum.
    c.cue_.playing = false;
    c.wake_tail_until_ = clock_us + 100;
    assert(feed(c, 32767, 1600));
    assert(packets.empty()); // Wake tail is also excluded.
    c.wake_tail_until_ = 0;
    assert(feed(c, 2000, 1600));
    assert(feed(c, 999, 31999));
    assert(eof_count() == 0 && c.protocol_.streaming);
    assert(feed(c, 999, 1));
#if CONFIG_JOHAN2_COMMAND_ENDPOINT
    assert(eof_count() == 1 && packets.back() == Packet{9});
    assert(c.protocol_.running && c.protocol_.command_active && !c.protocol_.streaming);
    assert(!c.protocol_.music_muted && !c.accepting_ && !c.command_active_);
    assert(c.end_cues == 1 && c.run_deadline_ == clock_us + 120000000);
    assert(std::string(c.assist_state_) == "processing");
    const auto id = std::to_string(c.protocol_.run_id);
    const auto transcript = "{\"id\":" + id +
        R"(,"type":"event","event":{"type":"stt-end","data":{"stt_output":{"text":"Hoe laat is het?"}}}})";
    assert(c.protocol_.receive(transcript.c_str()) == AssistProtocol::Event::Transcript);
    const auto reply = "{\"id\":" + id +
        R"(,"type":"event","event":{"type":"tts-end","data":{"tts_output":{"url":"/api/tts_proxy/test"}}}})";
    assert(c.protocol_.receive(reply.c_str()) == AssistProtocol::Event::SpeechReady);
    event(c, "run-end");
    assert(!c.protocol_.running);

    AssistClient no_vad;
    prepare(no_vad, false);
    assert(!no_vad.protocol_.finish_command_audio());
    assert(feed(no_vad, 2000, 1600) && feed(no_vad, 999, 32000));
    assert(!eof_count() && no_vad.protocol_.streaming);
    event(no_vad, "stt-vad-start");
    assert(feed(no_vad, 999, 32000) && eof_count() == 1);

    AssistClient stop;
    prepare(stop);
    stop.protocol_.stop_running = stop.protocol_.stop_streaming = true;
    stop.protocol_.stop_handler = 11;
    assert(feed(stop, 2000, 1600) && feed(stop, 0, 32000));
    assert(!eof_count() && stop.protocol_.streaming && stop.protocol_.stop_streaming);
    assert(!stop.protocol_.finish_command_audio());
    assert(std::all_of(packets.begin(), packets.end(), [](const Packet& p) { return p[0] == 11; }));

    AssistClient wake;
    prepare(wake);
    wake.protocol_.begin("", true, nullptr, false);
    event(wake, "run-start");
    assert(feed(wake, 2000, 1600) && feed(wake, 0, 32000));
    assert(!eof_count() && wake.protocol_.streaming && wake.protocol_.gate_wake_audio());
    assert(!wake.protocol_.finish_command_audio());

    AssistClient new_run;
    prepare(new_run);
    assert(feed(new_run, 30000, 1600));
    new_run.protocol_.cancel_run();
    prepare(new_run);
    assert(feed(new_run, 1000, 1600) && feed(new_run, 600, 32000));
    assert(!eof_count() && new_run.protocol_.streaming); // Reset peak per run.

    AssistClient failed_eof;
    prepare(failed_eof);
    fail_eof = true;
    assert(feed(failed_eof, 2000, 1600));
    assert(!feed(failed_eof, 999, 32000));
    assert(failed_eof.transport_failed_ && failed_eof.protocol_.running && failed_eof.protocol_.streaming);
    assert(failed_eof.end_cues == 0 && std::string(failed_eof.assist_state_) == "listening");
#else
    assert(!eof_count() && c.protocol_.running && c.protocol_.streaming);
    assert(c.accepting_ && c.end_cues == 0);
#endif
    AssistClient failed_data;
    prepare(failed_data);
    fail_data = true;
    assert(!feed(failed_data, 2000, 256));
    assert(failed_data.transport_failed_ && !eof_count());
    puts("Endpoint integration: cue/tail exclusion, normal EOF, subscription, routing, reset and failures passed");
}
'''

HARNESS = HARNESS.replace("@DRAIN@", block("for (int n = 0; n < 4 && accepting_.load()"))
HARNESS = HARNESS.replace("@SEND@", block("bool AssistClient::send_audio("))
HARNESS = HARNESS.replace("@CAPTURE@", block("bool AssistClient::send_capture_audio("))
with tempfile.TemporaryDirectory(prefix="johan2-command-endpoint-") as temp:
    source = Path(temp) / "test.cpp"
    binary = Path(temp) / "test"
    source.write_text(HARNESS)
    for enabled in (0, 1):
        subprocess.run([
            "c++", "-std=c++17", "-Wall", "-Wextra", "-Werror",
            "-fsanitize=address,undefined",
            f"-DCONFIG_JOHAN2_COMMAND_ENDPOINT={enabled}",
            "-I", str(ROOT / "main"),
            "-I", str(ROOT / "managed_components/bblanchon__arduinojson/src"),
            str(source), "-o", str(binary),
        ], check=True)
        subprocess.run([str(binary)], check=True)
