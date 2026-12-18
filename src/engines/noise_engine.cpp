#include "noise_engine.h"

namespace openmodular {

namespace {

constexpr std::uint32_t kMetallicFrequenciesHz[6] = {
    205, 369, 304, 523, 800, 540
};
constexpr std::uint32_t kPhaseIncrementPerHz = 89478;
constexpr std::uint32_t kPinkCoefficientQ15 = 768;
constexpr std::uint32_t kMetallicPitchBaseQ16 = 32768;
constexpr std::uint32_t kMetallicPitchRangeQ16 = 65536;

std::int16_t squareWave(std::uint32_t phase) {
    return (phase & 0x80000000U) != 0 ? 32767 : -32767;
}

} // namespace

NoiseEngine::NoiseEngine()
    : NoiseEngine(0xA341316CU) {
}

NoiseEngine::NoiseEngine(std::uint32_t seed) {
    init(seed);
}

void NoiseEngine::init(std::uint32_t seed) {
    randomState_ = seed == 0 ? 0xA341316CU : seed;
    for (std::uint8_t i = 0; i < 6; ++i) {
        phases_[i] = nextRandom();
    }
    setMetallicPitch(64);
    heldSample_ = whiteSample();
    samplesUntilClock_ = 0;
    pinkState_ = 0;
    particleSample_ = 0;
    particleSamplesRemaining_ = 0;
}

void NoiseEngine::setType(NoiseType type) {
    if (type <= NoiseType::Pink) {
        type_ = type;
    }
}

NoiseType NoiseEngine::getType() const {
    return type_;
}

void NoiseEngine::setRateHz(std::uint16_t rateHz) {
    if (rateHz == 0) {
        rateHz = 1;
    } else if (rateHz > kSampleRateHz) {
        rateHz = static_cast<std::uint16_t>(kSampleRateHz);
    }
    rateHz_ = rateHz;
}

void NoiseEngine::setMetallicPitch(std::uint8_t value) {
    if (value > 127) {
        value = 127;
    }
    const std::uint32_t pitchQ16 =
        kMetallicPitchBaseQ16 +
        static_cast<std::uint32_t>(value) * kMetallicPitchRangeQ16 / 127U;
    for (std::uint8_t i = 0; i < 6; ++i) {
        const std::uint32_t frequency =
            static_cast<std::uint32_t>(
                static_cast<std::uint64_t>(kMetallicFrequenciesHz[i]) *
                pitchQ16 >> 16);
        metallicIncrements_[i] = frequency * kPhaseIncrementPerHz;
    }
}

std::uint32_t NoiseEngine::nextRandom() {
    std::uint32_t value = randomState_;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    randomState_ = value;
    return value;
}

std::int16_t NoiseEngine::processMetallic() {
    std::int32_t sample = 0;
    for (std::uint8_t i = 0; i < 6; ++i) {
        phases_[i] += metallicIncrements_[i];
        sample += squareWave(phases_[i]);
    }
    sample /= 5;
    if (sample < -32768) {
        sample = -32768;
    } else if (sample > 32767) {
        sample = 32767;
    }
    return static_cast<std::int16_t>(sample);
}

std::int16_t NoiseEngine::whiteSample() {
    return static_cast<std::int16_t>(
        static_cast<std::int32_t>(nextRandom() >> 16) - 32768);
}

std::int16_t NoiseEngine::processWhite() {
    return whiteSample();
}

std::int16_t NoiseEngine::process() {
    switch (type_) {
    case NoiseType::White:
        return processWhite();
    case NoiseType::Metallic808:
        return processMetallic();
    case NoiseType::Clocked:
        if (samplesUntilClock_ == 0) {
            heldSample_ = whiteSample();
            const std::uint32_t period =
                (kSampleRateHz + rateHz_ / 2U) / rateHz_;
            samplesUntilClock_ = period > 0 ? period : 1;
        }
        --samplesUntilClock_;
        return static_cast<std::int16_t>(heldSample_);
    case NoiseType::Particle:
        if (particleSamplesRemaining_ == 0) {
            const std::uint64_t scaledRandom =
                static_cast<std::uint64_t>(nextRandom()) * kSampleRateHz;
            const std::uint64_t threshold =
                static_cast<std::uint64_t>(rateHz_) << 32;
            if (scaledRandom < threshold) {
                particleSample_ = whiteSample();
                particleSamplesRemaining_ = 3;
            }
        }
        if (particleSamplesRemaining_ != 0) {
            --particleSamplesRemaining_;
            return particleSample_;
        }
        return 0;
    case NoiseType::Pink: {
        const std::int32_t input = whiteSample();
        pinkState_ +=
            ((input - pinkState_) * static_cast<std::int32_t>(
                 kPinkCoefficientQ15)) >>
            15;
        return static_cast<std::int16_t>(pinkState_);
    }
    }
    return 0;
}

} // namespace openmodular
