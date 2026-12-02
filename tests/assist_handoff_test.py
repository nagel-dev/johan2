#!/usr/bin/env python3
"""Exercise the actual Assist task's wake/cue/start branches on a host."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main/assist_client.cpp").read_text()


def block(marker: str, include_condition: bool = False) -> str:
    start = SOURCE.index(marker)
    opening = SOURCE.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (SOURCE[end] == "{") - (SOURCE[end] == "}")
        end += 1
    return SOURCE[start if include_condition else opening + 1:end if include_condition else end - 1]


def method(name: str, return_type: str = "void") -> str:
    return block(f"{return_type} AssistClient::{name}(", True)


announcer = SOURCE.index("} else if (background_speech_ready(now))")
announcer = SOURCE[announcer + len("} else if ("):SOURCE.index(") {", announcer)]
startup = SOURCE.index("} else if (protocol_.authenticated && local_announcement_token_.empty()")
startup = SOURCE[startup + len("} else if ("):SOURCE.index(") {", startup)]

HARNESS = r'''
#include "assist_protocol.h"
#include "listening_cue.h"
#include "playback_job.h"
#include <atomic>
#include <cassert>
#include <cinttypes>
#include <cstdio>
#include <vector>
#define ESP_LOGI(...) do {} while (0)
#define ESP_LOGW(...) do {} while (0)
#define CONFIG_JOHAN2_HA_PIPELINE ""
#define CONFIG_JOHAN2_HA_REPLY_PLAYER ""
constexpr bool kEndCue = true, kDirectReplies = true;
static int64_t clock_us = 1000;
int64_t esp_timer_get_time() { return clock_us; }
uint32_t esp_random() { return 42; }
void xQueueReset(int) {}
struct Playback {
    int starts = 0;
    void cancel() {}
    bool start(const std::string&) { ++starts; return true; }
    bool start_listening_cue(bool ending) { assert(!ending); ++starts; return true; }
};
struct AssistClient {
    AssistProtocol protocol_;
    AssistClient() { protocol_.wake_control_ready = true; }
    ListeningCueGate cue_;
    Playback tts_;
    std::atomic<bool> accepting_{true}, command_active_{false}, transport_failed_{false};
    int audio_queue_ = 0;
    bool wake_handoff_ = false, remote_start_pending_ = false, followup_ = false;
    bool followup_used_ = false, followup_speech_seen_ = false;
    PlaybackJob playback_;
    unsigned followup_count_ = 0;
    int64_t wake_at_ = 0, conversation_last_ = 0, wake_tail_until_ = 0;
    int64_t retry_at_ = 0, followup_deadline_ = 0, run_deadline_ = 0;
    static constexpr int64_t kWakeTailUs = 600000, kFollowupUs = 3000000;
    static constexpr int64_t kConversationIdleUs = 300000000;
    char conversation_id_[32] = "same-conversation";
    const char* assist_state_ = "idle";
    std::string local_announcement_token_, deferred_reply_;
    std::vector<std::string> sent;
    bool send_text(const std::string& s) { sent.push_back(s); return true; }
    void publish_state(const char* state) { assist_state_ = state; }
    void cancel_local_announcement() {}
    void reset_audio(bool preserve_end_cue = false);
    void request_listening_cue(bool ending = false);
    bool background_speech_ready(int64_t now) const;
    bool start_playback(PlaybackJob::Kind kind, int64_t deadline, const std::string& url = {});
    void cancel_command(bool stop_playback);
    void wake() { @WAKE@ }
    void listening() { @LISTENING@ }
    void finish_event(AssistProtocol::Event result, bool was_command_capture) { @FINISH@ }
    void schedule_cue() { const auto now = clock_us; @CUE@ }
    void launch() { const auto now = clock_us; const bool voice_allowed = true; @LAUNCH@ }
    void apply_wake_switch() { @WAKE_SWITCH@ }
    bool notification_ready() { const auto now = clock_us; return @ANNOUNCER@; }
    bool startup_ready() { const auto now = clock_us; return @STARTUP@; }
};
@METHODS@
void event(AssistClient& c, const char* kind, int handler = 7) {
    const auto s = std::string("{\"id\":") + std::to_string(c.protocol_.run_id) +
        ",\"type\":\"event\",\"event\":{\"type\":\"" + kind +
        "\",\"data\":{\"runner_data\":{\"stt_binary_handler_id\":" +
        std::to_string(handler) + "}}}}";
    c.protocol_.receive(s.c_str());
}
AssistClient* prepare(bool end_cue_enabled) {
    auto* c = new AssistClient;
    c->protocol_.authenticated = true;
    c->protocol_.end_cue_enabled = end_cue_enabled;
    c->protocol_.begin("", true, "same-conversation");
    event(*c, "run-start");
    assert(c->protocol_.receive(R"({"id":1,"type":"event","event":{"type":"wake_word-end","data":{"wake_word_output":{"wake_word_id":"hey_jarvis"}}}})") == AssistProtocol::Event::Wake);
    c->wake();
    assert(c->wake_handoff_ && c->remote_start_pending_ && !c->accepting_);
    assert(!c->protocol_.running && !c->protocol_.streaming);
    JsonDocument d; deserializeJson(d, c->sent.back());
    assert(d["type"] == "unsubscribe_events" && d["subscription"] == 1);
    return c;
}
int main() {
    // A paused wake word closes only the passive run; explicit starts still work.
    AssistClient paused;
    paused.protocol_.authenticated = true;
    paused.protocol_.wake_word_enabled = false;
    paused.launch();
    assert(!paused.protocol_.running && paused.sent.empty());
    paused.remote_start_pending_ = true;
    paused.launch();
    assert(paused.protocol_.running && !paused.protocol_.waiting_for_wake());
    paused.apply_wake_switch();
    assert(paused.protocol_.running); // Do not cancel an explicit command.
    paused.cancel_command(false);
    paused.protocol_.wake_word_enabled = true;
    paused.protocol_.wake_control_ready = false;
    paused.launch();
    assert(!paused.protocol_.running); // Wait for the restored HA switch.
    paused.protocol_.wake_control_ready = true;
    paused.launch();
    assert(paused.protocol_.waiting_for_wake());
    paused.protocol_.wake_word_enabled = false;
    paused.apply_wake_switch();
    assert(!paused.protocol_.running && !paused.accepting_);
    paused.launch();
    assert(!paused.protocol_.running); // A paused listener must stay stopped.
    paused.protocol_.wake_word_enabled = true;
    paused.launch();
    assert(paused.protocol_.waiting_for_wake());
    // Both paths retain their original common gates; only startup needs HA
    // authentication and must yield to a queued local announcement.
    for (unsigned flags = 0; flags < 1024; ++flags) {
        AssistClient c;
        c.protocol_.command_active = flags & 1;
        c.protocol_.announcement_pending = flags & 2;
        c.remote_start_pending_ = flags & 4;
        c.wake_handoff_ = flags & 8;
        if (flags & 16) c.playback_.begin(PlaybackJob::Kind::Reply, 10000000);
        if (flags & 32) c.deferred_reply_ = "reply";
        c.cue_.pending = flags & 64;
        c.cue_.playing = flags & 128;
        c.protocol_.authenticated = flags & 256;
        if (flags & 512) c.local_announcement_token_ = "notification";
        const bool common = !c.protocol_.command_active && !c.protocol_.announcement_pending &&
            !c.remote_start_pending_ && !c.wake_handoff_ && !c.playback_.speech() &&
            c.deferred_reply_.empty() && !c.cue_.blocked(clock_us);
        assert(c.notification_ready() == common);
        assert(c.startup_ready() == (common && c.protocol_.authenticated && c.local_announcement_token_.empty()));
    }
    // The settling interval after a cue blocks both paths even without a pending cue.
    AssistClient settling;
    settling.protocol_.authenticated = true;
    settling.cue_.resume_at = clock_us + 80;
    assert(!settling.notification_ready() && !settling.startup_ready());
    clock_us = settling.cue_.resume_at;
    assert(settling.notification_ready() && settling.startup_ready());

    for (bool end_cue_enabled : {false, true}) {
        clock_us = 1000;
        auto* c = prepare(end_cue_enabled);
        // Pending notifications must neither steal nor deadlock command startup.
        c->local_announcement_token_ = "queued-notification";
        c->schedule_cue();
        assert(!c->notification_ready());
        c->launch();
        assert(c->protocol_.running && c->wake_handoff_ && !c->remote_start_pending_);
        assert(!c->notification_ready()); // STT is not ready yet.
        assert(c->local_announcement_token_ == "queued-notification");
        JsonDocument d; deserializeJson(d, c->sent.back());
        assert(d["start_stage"] == "stt" && d["conversation_id"] == "same-conversation");
        assert(c->cue_.pending); // Starts always beep, including when HA disables the end cue.
        c->schedule_cue(); // Also valid before the server's run-start/STT-start.
        assert(c->cue_.pending && c->tts_.starts == 0);
        event(*c, "run-start", 9);
        event(*c, "stt-start");
        c->listening();
        assert(!c->wake_handoff_ && c->protocol_.active_handler() == 9);
        assert(c->wake_at_ == 1000 && c->conversation_last_ == 1000);
        assert(!c->notification_ready());
        clock_us = 601000;
        c->schedule_cue();
        assert(c->tts_.starts == 1);
        c->listening(); // Duplicate STT-start must not add a second beep.
        c->schedule_cue();
        assert(c->tts_.starts == 1 && !c->cue_.pending);
        c->cancel_command(false);
        assert(!c->wake_handoff_ && !c->protocol_.running && !c->remote_start_pending_);
        delete c;
        // Explicit cancellation while still between subscriptions must rearm idle.
        c = prepare(end_cue_enabled);
        c->cancel_command(false);
        assert(!c->cue_.pending && !c->wake_handoff_ && !c->remote_start_pending_);
        assert(std::string(c->assist_state_) == "idle");
        delete c;
    }
    clock_us = 1000000;
    AssistClient silent;
    silent.protocol_.authenticated = true;
    silent.protocol_.begin("", true, "same-conversation", true);
    auto result = silent.protocol_.receive(R"({"id":1,"type":"event","event":{"type":"error","data":{"code":"stt-no-text-recognized"}}})");
    silent.finish_event(result, true);
    assert(!silent.followup_ && !silent.remote_start_pending_);
    assert(std::string(silent.assist_state_) == "idle");
    assert(silent.retry_at_ == clock_us + 250000);
    assert(silent.cue_.pending == kEndCue);
    clock_us += 250000;
    if (kEndCue) {
        assert(silent.cue_.pending_end);
        silent.launch();
        assert(!silent.protocol_.running); // The end cue must complete before rearming.
        silent.cue_.pending = false;
    }
    silent.launch();
    JsonDocument next;
    deserializeJson(next, silent.sent.back());
    assert(next["start_stage"] == "wake_word"); // Do not reopen command capture.
    // A queued announcement must wait while a requested follow-up starts.
    AssistClient followup;
    followup.protocol_.authenticated = true;
    followup.remote_start_pending_ = true;
    followup.followup_ = true;
    followup.local_announcement_token_ = "queued-notification";
    assert(!followup.notification_ready());
    followup.launch();
    assert(followup.protocol_.running && !followup.remote_start_pending_);
    JsonDocument followup_request;
    deserializeJson(followup_request, followup.sent.back());
    assert(followup_request["start_stage"] == "stt");
    assert(followup.local_announcement_token_ == "queued-notification");
    // Remote starts and follow-ups enter STT without a wake handoff and always beep too.
    for (bool end_cue_enabled : {false, true}) {
        AssistClient direct;
        direct.protocol_.authenticated = true;
        direct.protocol_.end_cue_enabled = end_cue_enabled;
        direct.protocol_.begin("", true, "same-conversation", true);
        event(direct, "run-start");
        event(direct, "stt-start");
        direct.listening();
        assert(direct.cue_.pending && !direct.cue_.pending_end);
        direct.schedule_cue();
        assert(direct.tts_.starts == 1);
    }
    // A required start cue cannot turn into silent command capture when playback stays busy.
    clock_us = 1000;
    auto* busy = prepare(false);
    busy->playback_.begin(PlaybackJob::Kind::Reply, clock_us + 10000000);
    clock_us = 601000;
    busy->schedule_cue();
    assert(busy->cue_.pending && busy->tts_.starts == 0);
    clock_us = 901001;
    busy->schedule_cue();
    assert(!busy->cue_.pending && !busy->remote_start_pending_ && !busy->wake_handoff_);
    assert(!busy->protocol_.running && !busy->accepting_);
    assert(std::string(busy->assist_state_) == "error");
    delete busy;
    puts("Assist handoff: mandatory single start cue, HA end-cue settings, remote/follow-up starts and cancellation passed");
}
'''
HARNESS = HARNESS.replace("@WAKE@", block("} else if (result == AssistProtocol::Event::Wake) {"))
HARNESS = HARNESS.replace("@LISTENING@", block("} else if (result == AssistProtocol::Event::Listening) {"))
HARNESS = HARNESS.replace("@FINISH@", block("} else if (result == AssistProtocol::Event::Error || result == AssistProtocol::Event::Finished ||"))
HARNESS = HARNESS.replace("@CUE@", block("if (cue_.pending && !cue_.playing) {", True))
HARNESS = HARNESS.replace("@LAUNCH@", block("if (voice_allowed &&", True))
HARNESS = HARNESS.replace("@WAKE_SWITCH@", block("if (!protocol_.wake_word_enabled && protocol_.waiting_for_wake())", True))
HARNESS = HARNESS.replace("@ANNOUNCER@", announcer)
HARNESS = HARNESS.replace("@STARTUP@", startup)
HARNESS = HARNESS.replace("@METHODS@", "\n".join(
    [method(n) for n in ["reset_audio", "request_listening_cue", "cancel_command"]]
    + [method("start_playback", "bool"), method("background_speech_ready", "bool")]))
with tempfile.TemporaryDirectory(prefix="johan2-assist-handoff-") as temp:
    source = Path(temp) / "test.cpp"
    binary = Path(temp) / "test"
    for end_cue_build in (True, False):
        source.write_text(HARNESS.replace("kEndCue = true", f"kEndCue = {str(end_cue_build).lower()}"))
        subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                        "-I", str(ROOT / "main"), "-I", str(ROOT / "managed_components/bblanchon__arduinojson/src"),
                        str(source), "-o", str(binary)], check=True)
        subprocess.run([str(binary)], check=True)
