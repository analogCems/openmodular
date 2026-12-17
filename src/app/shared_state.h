#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

#include <hardware/sync.h>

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
    volatile std::uint32_t cutoffHzBits{floatToBits(1000.0f)};
    volatile std::uint32_t resonanceBits{floatToBits(0.707f)};
    volatile std::uint32_t pitchBits{floatToBits(0.0f)};

    volatile std::uint32_t cvIn{0};
    volatile std::uint32_t potA{0};
    volatile std::uint32_t potB{0};
    volatile std::uint32_t gateIn{0};
    volatile std::uint32_t gateOut{0};

    void setParams(const SynthParams& params) {
        cutoffHzBits = floatToBits(params.cutoffHz);
        __dmb();
        resonanceBits = floatToBits(params.resonance);
        __dmb();
        pitchBits = floatToBits(params.pitch);
        __dmb();
    }

    SynthParams getParams() const {
        return SynthParams(
            bitsToFloat(readVolatile(cutoffHzBits)),
            bitsToFloat(readVolatile(resonanceBits)),
            bitsToFloat(readVolatile(pitchBits)));
    }

private:
    static std::uint32_t readVolatile(const volatile std::uint32_t& value) {
        const std::uint32_t result = value;
        __dmb();
        return result;
    }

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
