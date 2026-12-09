#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstring>

namespace openmodular {

struct SynthParams {
    float cutoffHz;
    float resonance;
    float pitch;

    constexpr SynthParams(
        float cutoff = 1000.0f,
        float resonance = 0.707f,
        float pitch = 0.0f)
        : cutoffHz(cutoff), resonance(resonance), pitch(pitch) {}
};

class SharedState {
public:
    std::atomic<std::uint32_t> cutoffHzBits{floatToBits(1000.0f)};
    std::atomic<std::uint32_t> resonanceBits{floatToBits(0.707f)};
    std::atomic<std::uint32_t> pitchBits{floatToBits(0.0f)};

    std::atomic<std::uint32_t> cvIn{0};
    std::atomic<std::uint32_t> potA{0};
    std::atomic<std::uint32_t> potB{0};
    std::atomic<std::uint32_t> gateIn{0};
    std::atomic<std::uint32_t> gateOut{0};

    void setParams(const SynthParams& params) {
        cutoffHzBits.store(floatToBits(params.cutoffHz), std::memory_order_relaxed);
        resonanceBits.store(floatToBits(params.resonance), std::memory_order_relaxed);
        pitchBits.store(floatToBits(params.pitch), std::memory_order_relaxed);
    }

    SynthParams getParams() const {
        return SynthParams(
            bitsToFloat(cutoffHzBits.load(std::memory_order_relaxed)),
            bitsToFloat(resonanceBits.load(std::memory_order_relaxed)),
            bitsToFloat(pitchBits.load(std::memory_order_relaxed)));
    }

private:
    static std::uint32_t floatToBits(float value) {
        std::uint32_t bits = 0;
        static_assert(sizeof(value) == sizeof(bits), "float and uint32_t sizes must match");
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    static float bitsToFloat(std::uint32_t bits) {
        float value = 0.0f;
        std::memcpy(&value, &bits, sizeof(value));
        return value;
    }
};

inline SharedState sharedState;

} // namespace openmodular
