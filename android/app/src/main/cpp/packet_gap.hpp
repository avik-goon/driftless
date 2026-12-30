#pragma once

#include <cstdint>

namespace driftless {

// Sequence policy only. The receiver owns decoder state and PCM storage.
struct PacketGap {
    bool late;
    uint32_t missing;

    constexpr bool reset_decoder() const { return missing > 2; }

    // Only the immediately preceding frame can use the new packet's FEC.
    constexpr bool use_fec(uint32_t index, bool has_fec) const {
        return has_fec && index + 1 == missing;
    }
};

constexpr PacketGap classify_gap(uint32_t expected, uint32_t received) {
    if (received < expected) return {true, 0};
    return {false, received - expected};
}

} // namespace driftless
