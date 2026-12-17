#include "quantizer.h"

#include <limits>

namespace openmodular {

namespace {

constexpr std::uint16_t kOctaveMask = 0x0FFF;
constexpr std::uint16_t kDacMaximum = 65535;
constexpr int kBaseNote = 36;

constexpr ScaleDefinition kScaleDefinitions[] = {
    {"Chromatic", 0x0FFF},
    {"Major", 0x0AB5},
    {"Minor", 0x05AD},
    {"Pentatonic Minor", 0x04A9},
    {"Pentatonic Major", 0x0295},
    {"Dorian", 0x06AD},
    {"Phrygian Dominant", 0x05B3},
    {"Hirajoshi", 0x018D},
    {"Whole Tone", 0x0555},
    {"Fifths+Octaves", 0x0081},
};

constexpr std::size_t kScaleCount =
    sizeof(kScaleDefinitions) / sizeof(kScaleDefinitions[0]);

int pitchClass(std::int64_t semitone, std::uint8_t rootNote) {
    const std::int64_t relative =
        (semitone - static_cast<std::int64_t>(rootNote)) % 12;
    return static_cast<int>(relative < 0 ? relative + 12 : relative);
}

} // namespace

Quantizer::Quantizer()
    : scaleMask_(kScaleDefinitions[0].mask),
      scaleName_(kScaleDefinitions[0].name),
      rootNote_(0),
      countsPerVolt_(13107.0f),
      offsetCounts_(0) {
}

Quantizer::Quantizer(float countsPerVolt, std::int32_t offsetCounts)
    : Quantizer() {
    setCountsPerVolt(countsPerVolt);
    setOffsetCounts(offsetCounts);
}

void Quantizer::setScaleIndex(std::size_t idx) {
    if (idx >= kScaleCount) {
        return;
    }

    scaleMask_ = kScaleDefinitions[idx].mask;
    scaleName_ = kScaleDefinitions[idx].name;
}

const char* Quantizer::getScaleName() const {
    return scaleName_;
}

std::size_t Quantizer::getScaleCount() const {
    return kScaleCount;
}

void Quantizer::setCustomMask(std::uint16_t mask) {
    scaleMask_ = mask & kOctaveMask;
    scaleName_ = "Custom";
}

void Quantizer::setRootNote(std::uint8_t semitone) {
    rootNote_ = semitone < 12 ? semitone : static_cast<std::uint8_t>(semitone % 12);
}

void Quantizer::setCountsPerVolt(float countsPerVolt) {
    if (countsPerVolt >= 0.0f && countsPerVolt <= 1000000.0f) {
        countsPerVolt_ = countsPerVolt;
    }
}

void Quantizer::setOffsetCounts(std::int32_t offsetCounts) {
    offsetCounts_ = offsetCounts;
}

int Quantizer::quantizeSemitone(int semitone) const {
    if (scaleMask_ == 0) {
        return semitone;
    }

    const std::int64_t input = semitone;
    for (int distance = 0; distance <= 6; ++distance) {
        const std::int64_t lower = input - distance;
        if (lower >= std::numeric_limits<int>::min() &&
            (scaleMask_ & (1u << pitchClass(lower, rootNote_))) != 0) {
            return static_cast<int>(lower);
        }

        if (distance != 0) {
            const std::int64_t upper = input + distance;
            if (upper <= std::numeric_limits<int>::max() &&
                (scaleMask_ & (1u << pitchClass(upper, rootNote_))) != 0) {
                return static_cast<int>(upper);
            }
        }
    }

    return semitone;
}

std::uint16_t Quantizer::semitoneToDacRaw(int semitone) const {
    const int quantized = quantizeSemitone(semitone);
    const float volts =
        (static_cast<float>(quantized) - static_cast<float>(kBaseNote)) / 12.0f;
    const float raw = volts * countsPerVolt_ +
        static_cast<float>(offsetCounts_);

    if (raw <= 0.0f) {
        return 0;
    }
    if (raw >= static_cast<float>(kDacMaximum)) {
        return kDacMaximum;
    }
    return static_cast<std::uint16_t>(raw);
}

} // namespace openmodular
