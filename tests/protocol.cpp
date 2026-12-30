#include "protocol.hpp"

#include <array>
#include <bit>
#include <cstdio>

using namespace driftless;

static_assert(sizeof(AudioPacketHeader) == 26);
static_assert(sizeof(TelemetryPacket) == 40);
static_assert(sizeof(DiscoveryBeacon) == 78);
static_assert(kProtocolMagic == 0x4C44);

int main() {
    const AudioPacketHeader header{
        kProtocolMagic, kProtocolVersion | kFlagOpus, kAudioProfileStereo10ms,
        0x12345678, 0x0102030405060708ULL, 0x0123, 0x1020304050607080ULL
    };
    const std::array<uint8_t, 26> wire{
        0x44, 0x4c, 0x11, 0x01, 0x78, 0x56, 0x34, 0x12,
        8, 7, 6, 5, 4, 3, 2, 1, 0x23, 0x01,
        0x80, 0x70, 0x60, 0x50, 0x40, 0x30, 0x20, 0x10
    };
    if (std::bit_cast<std::array<uint8_t, 26>>(header) != wire) {
        std::fputs("Audio header differs from the little-endian v1 wire layout\n", stderr);
        return 1;
    }
}
