#pragma once
#include <cstdint>

struct PlaybackJob {
    enum class Kind { None, Reply, Announcement, Startup, StartCue, EndCue };

    bool active() const { return kind != Kind::None; }
    bool is(Kind value) const { return kind == value; }
    bool speech() const { return active() && kind != Kind::StartCue && kind != Kind::EndCue; }
    void begin(Kind value, int64_t until) {
        kind = value;
        deadline = until;
        timed_out = false;
        cancelled = false;
    }
    void clear() { *this = {}; }

    Kind kind{Kind::None};
    int64_t deadline{0};
    bool timed_out{false};
    bool cancelled{false};
};
