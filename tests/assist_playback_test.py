#!/usr/bin/env python3
"""Exercise the Assist task's real playback start, cancellation and completion paths."""
from pathlib import Path
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
SOURCE = (ROOT / "main/assist_client.cpp").read_text()


def block(marker: str) -> str:
    start = SOURCE.index(marker)
    opening = SOURCE.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (SOURCE[end] == "{") - (SOURCE[end] == "}")
        end += 1
    return SOURCE[start:end]


HARNESS = r'''
#include "playback_job.h"
#include <algorithm>
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#define ESP_LOGI(...) do {} while (0)
#define ESP_LOGW(...) do {} while (0)
#define CONFIG_JOHAN2_HA_REPLY_PLAYER "fallback"
int64_t clock_us = 100;
int64_t esp_timer_get_time() { return clock_us; }
void xQueueReset(int) {}
struct TtsPlayer {
    enum Result { None, Ok, Unsupported, Failed, CueDone, Cancelled };
    Result result = None;
    bool can_start = true;
    bool cue_ending = false;
    int starts = 0, cancels = 0;
    bool start(const std::string&) { ++starts; return can_start; }
    bool start_listening_cue(bool ending) { ++starts; cue_ending = ending; return can_start; }
    void cancel() { ++cancels; }
    Result poll() { Result r = result; result = None; return r; }
};
struct Cue {
    int finishes = 0;
    void finished(int64_t) { ++finishes; }
};
struct AssistClient {
    PlaybackJob playback_;
    TtsPlayer tts_;
    Cue cue_;
    int audio_queue_ = 0;
    bool remote_start_pending_ = false, local_success = false;
    bool wake_handoff_ = false;
    struct { bool command_active = false, streaming = false; } protocol_;
    int forwards = 0, local_finished = 0, command_cancels = 0;
    int64_t retry_at_ = 0, speech_at_ = 0;
    std::string local_announcement_token_, local_announcement_url_, state;
    bool start_playback(PlaybackJob::Kind kind, int64_t deadline, const std::string& url = {});
    void cancel_local_announcement();
    void finish_local_announcement(bool success) {
        ++local_finished; local_success = success;
        local_announcement_token_.clear(); local_announcement_url_.clear();
    }
    void publish_state(const char* value) { state = value; }
    void cancel_command(bool stop_playback) { assert(!stop_playback); ++command_cancels; }
    void forward_to_player() { ++forwards; }
    void tick(int64_t now) { @POLL@ }
};
@START@
@CANCEL@
int main() {
    using Kind = PlaybackJob::Kind;
    AssistClient c;
    assert(!c.start_playback(Kind::None, 100, "url"));
    c.tts_.can_start = false;
    assert(!c.start_playback(Kind::Reply, 100, "url") && !c.playback_.active());
    c.tts_.can_start = true;
    assert(c.start_playback(Kind::Reply, 200, "url"));
    const int starts = c.tts_.starts;
    assert(!c.start_playback(Kind::StartCue, 0) && c.tts_.starts == starts);
    c.tts_.result = TtsPlayer::Unsupported;
    c.tick(150);
    assert(!c.playback_.active() && c.forwards == 1 && c.state == "speaking");

    assert(c.start_playback(Kind::Reply, 200, "url"));
    c.tick(200);
    assert(c.playback_.is(Kind::Reply) && c.playback_.timed_out && c.tts_.cancels == 1);
    c.tick(201);
    assert(c.tts_.cancels == 1); // Timeout cannot release the task or cancel twice.
    c.tts_.result = TtsPlayer::Unsupported;
    c.tick(202);
    assert(!c.playback_.active() && c.forwards == 1 && c.state == "error");

    assert(c.start_playback(Kind::Reply, 300, "url"));
    c.tts_.result = TtsPlayer::Cancelled;
    c.tick(250);
    assert(c.forwards == 1 && c.state == "idle");

    c.local_announcement_token_ = "token";
    assert(c.start_playback(Kind::Announcement, 300, "url"));
    c.cancel_local_announcement();
    assert(c.playback_.cancelled && c.local_finished == 0);
    c.tts_.result = TtsPlayer::Ok; // A late successful completion must not undo cancellation.
    c.tick(250);
    assert(c.local_finished == 1 && !c.local_success && !c.playback_.active());

    c.local_announcement_token_ = "queued";
    c.cancel_local_announcement();
    assert(c.local_finished == 2 && !c.local_success);
    c.local_announcement_token_ = "success";
    assert(c.start_playback(Kind::Announcement, 300, "url"));
    c.tts_.result = TtsPlayer::Ok;
    c.tick(250);
    assert(c.local_finished == 3 && c.local_success);
    assert(c.start_playback(Kind::Startup, 300, "url"));
    c.tts_.result = TtsPlayer::Unsupported;
    c.tick(250);
    assert(c.forwards == 1 && c.local_finished == 3);

    for (auto kind : {Kind::StartCue, Kind::EndCue}) {
        assert(c.start_playback(kind, 0));
        assert(c.tts_.cue_ending == (kind == Kind::EndCue));
        c.tick(1000); // Cues do not use the speech timeout.
        assert(c.playback_.is(kind));
        c.tts_.result = TtsPlayer::CueDone;
        c.tick(1001);
        assert(!c.playback_.active());
    }
    assert(c.cue_.finishes == 2);
    c.protocol_.command_active = c.protocol_.streaming = true;
    for (auto kind : {Kind::StartCue, Kind::EndCue}) {
        assert(c.start_playback(kind, 0));
        c.tts_.result = TtsPlayer::Failed;
        c.state = "listening";
        c.tick(1002);
        assert(!c.playback_.active() && c.command_cancels == 1);
        assert(c.state == (kind == Kind::StartCue ? "error" : "listening"));
    }
    assert(c.start_playback(Kind::StartCue, 0));
    c.tts_.result = TtsPlayer::Cancelled;
    c.tick(1003);
    assert(!c.playback_.active() && c.command_cancels == 1);
    c.protocol_.command_active = c.protocol_.streaming = false;
    assert(c.start_playback(Kind::StartCue, 0));
    c.tts_.result = TtsPlayer::Failed;
    c.tick(1004);
    assert(c.command_cancels == 1); // The command already ended before the cue result arrived.
    c.wake_handoff_ = true;
    assert(c.start_playback(Kind::StartCue, 0));
    c.tts_.result = TtsPlayer::Failed;
    c.tick(1005);
    assert(c.command_cancels == 2 && c.state == "error");
    puts("Assist playback job: exclusion, timeout, cancellation, fallback and cues passed");
}
'''

HARNESS = HARNESS.replace("@POLL@", block("if (playback_.active()) {"))
HARNESS = HARNESS.replace("@START@", block("bool AssistClient::start_playback("))
HARNESS = HARNESS.replace("@CANCEL@", block("void AssistClient::cancel_local_announcement("))
with tempfile.TemporaryDirectory(prefix="johan2-assist-playback-") as temp:
    source = Path(temp) / "test.cpp"
    binary = Path(temp) / "test"
    source.write_text(HARNESS)
    subprocess.run(["c++", "-std=c++17", "-Wall", "-Wextra", "-Werror", "-fsanitize=address,undefined",
                    "-I", str(ROOT / "main"), str(source), "-o", str(binary)], check=True)
    subprocess.run([str(binary)], check=True)
