#include "command_endpoint.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cstdio>
#include <vector>

static bool window(CommandEndpoint& endpoint, int16_t level, bool speech = true) {
    std::array<int16_t, CommandEndpoint::kWindowSamples> samples;
    samples.fill(level);
    return endpoint.feed(samples.data(), samples.size(), speech);
}

int main() {
    CommandEndpoint endpoint;
    assert(!window(endpoint, 2000, false));
    for (int i = 0; i < 50; ++i) assert(!window(endpoint, 999, false));
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, 999));
    assert(window(endpoint, 999));
    assert(!window(endpoint, 0)); // Signal completion only once.

    endpoint.reset();
    assert(!window(endpoint, 2000));
    for (int i = 0; i < 25; ++i) assert(!window(endpoint, 1000)); // Exactly half is not below.
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, 999));
    assert(!window(endpoint, 1000)); // A louder window resets the consecutive interval.
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, 999));
    assert(window(endpoint, 999));

    endpoint.reset();
    for (int i = 0; i < 40; ++i) assert(!window(endpoint, 0)); // No nonzero reference.
    assert(!window(endpoint, 2000));
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, 999));
    assert(!window(endpoint, 4000)); // A later maximum changes the relative threshold.
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, 1999));
    assert(window(endpoint, 1999));

    endpoint.reset();
    std::array<int16_t, CommandEndpoint::kWindowSamples> spike;
    spike.fill(1000);
    spike[0] = 32767;
    assert(!endpoint.feed(spike.data(), spike.size(), true));
    for (int i = 0; i < 30; ++i) assert(!window(endpoint, 900)); // Not a sample-peak threshold.

    endpoint.reset();
    assert(!window(endpoint, -32768));
    for (int i = 0; i < 25; ++i) assert(!window(endpoint, -16384));
    for (int i = 0; i < 19; ++i) assert(!window(endpoint, -16383));
    assert(window(endpoint, -16383)); // Full negative scale must not overflow.

    std::vector<int16_t> signal(1600 + 32000, 999);
    std::fill_n(signal.begin(), 1600, 2000);
    endpoint.reset();
    assert(!endpoint.feed(signal.data(), signal.size() - 1, true));
    assert(endpoint.feed(signal.data() + signal.size() - 1, 1, true));
    endpoint.reset();
    for (size_t offset = 0; offset < signal.size();) {
        const size_t count = std::min(size_t{256}, signal.size() - offset);
        const bool ended = endpoint.feed(signal.data() + offset, count, true);
        offset += count;
        assert(ended == (offset == signal.size()));
    }
    endpoint.reset();
    assert(!window(endpoint, 100)); // The previous command's large peak cannot leak.
    for (int i = 0; i < 30; ++i) assert(!window(endpoint, 60));
    puts("Endpoint: strict half-RMS threshold, 2-second boundary, continuity, chunks, reset and overflow passed");
}
