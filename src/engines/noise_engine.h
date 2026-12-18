#pragma once

#include <cstdint>

namespace openmodular {

enum class NoiseType : std::uint8_t {
    White = 0,
    Metallic808,
    Clocked,
    Particle,
    Pink
};

class NoiseEngine {
public:
    static constexpr std::uint32_t kSampleRateHz = 48000;

    NoiseEngine();
    explicit NoiseEngine(std::uint32_t seed);

    void init(std::uint32_t seed);
    void setType(NoiseType type);
    NoiseType getType() const;
    void setRateHz(std::uint16_t rateHz);
    void setMetallicPitch(std::uint8_t value);
    std::int16_t processWhite();
    std::int16_t processMetallic();
    std::int16_t process();

private:
    std::uint32_t nextRandom();
    std::int16_t whiteSample();

    NoiseType type_ = NoiseType::White;
    std::uint32_t randomState_ = 0xA341316CU;
    std::uint32_t phases_[6]{};
    std::uint32_t metallicIncrements_[6]{};
    std::uint32_t rateHz_ = 1200;
    std::uint32_t samplesUntilClock_ = 0;
    std::int32_t heldSample_ = 0;
    std::int32_t pinkState_ = 0;
    std::int16_t particleSample_ = 0;
    std::uint8_t particleSamplesRemaining_ = 0;
};

} // namespace openmodular
