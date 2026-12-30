#include "packet_gap.hpp"
#include "protocol.hpp"
#include "ring_buffer.hpp"

#include <array>
#include <cstdio>

using namespace driftless;

// expected = 10 means packet 9 has already played.
static_assert(classify_gap(10, 9).late);
static_assert(classify_gap(10, 7).late);
constexpr auto on_time = classify_gap(10, 10);
static_assert(!on_time.late && on_time.missing == 0);
constexpr auto one = classify_gap(10, 11);
static_assert(one.missing == 1 && !one.reset_decoder());
static_assert(!one.use_fec(0, false) && one.use_fec(0, true));
constexpr auto two = classify_gap(10, 12);
static_assert(two.missing == 2 && !two.reset_decoder());
static_assert(!two.use_fec(0, true)); // PLC even when FEC is available
static_assert(two.use_fec(1, true) && !two.use_fec(1, false));
static_assert(classify_gap(10, 13).reset_decoder());

#define CHECK(expr) do { if (!(expr)) { std::fprintf(stderr, "%s failed\n", #expr); return 1; } } while (0)

int main() {
    constexpr uint32_t target = 15 * kSampleRate / 1000;
    constexpr uint32_t cap = target + 10 * kSampleRate / 1000;
    SpscPcmRingBuffer ring;
    std::array<int16_t, kFrameSamples * 2> pcm{};
    for (uint32_t i = 0; i < kFrameSamples; ++i) {
        pcm[2 * i] = i + 1;
        pcm[2 * i + 1] = -pcm[2 * i];
    }
    uint32_t dropped = 0, underruns = 0;
    std::array<int16_t, 2> first{};

    // Fill exactly to the ceiling, then force the producer to evict old samples.
    CHECK(ring.push(pcm.data(), 480, cap) == 0);
    CHECK(ring.push(pcm.data(), 480, cap) == 0);
    CHECK(ring.push(pcm.data(), 240, cap) == 0);
    CHECK(ring.push(pcm.data(), 120, cap) == 120);
    CHECK(ring.available_frames() == cap);
    ring.pop(first.data(), 1, target, cap, dropped, underruns);
    CHECK(dropped == 0 && first[0] == 121 && first[1] == -121);

    // A reduced consumer cap trims to the target, not just to the ceiling.
    ring.reset();
    for (int i = 0; i < 3; ++i) CHECK(ring.push(pcm.data(), 480, 1440) == 0);
    ring.pop(first.data(), 1, target, cap, dropped, underruns);
    CHECK(dropped == 720 && ring.available_frames() == target - 1);
    CHECK(first[0] == 241 && first[1] == -241);
    CHECK(underruns == 0);
}
