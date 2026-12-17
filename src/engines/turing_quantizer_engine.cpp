#include "turing_quantizer_engine.h"

namespace openmodular {

namespace {

constexpr std::uint8_t kMinimumLength = 2;
constexpr std::uint8_t kMaximumLength = 16;
constexpr std::uint8_t kMaximumPercent = 100;
constexpr int kBaseNote = 36;
constexpr std::uint8_t kMaximumOctaveRange = 8;

std::uint8_t clampPercent(std::uint8_t percent) {
    return percent > kMaximumPercent ? kMaximumPercent : percent;
}

} // namespace

TuringQuantizerEngine::TuringQuantizerEngine(std::uint32_t seed)
    : quantizer_(),
      randomState_(seed == 0 ? 1 : seed),
      shiftRegister_(static_cast<std::uint16_t>(seed == 0 ? 1 : seed)),
      length_(kMaximumLength),
      probability_(50),
      gateDensity_(50),
      octaveRange_(4),
      outputSemitone_(kBaseNote),
      previousClockHigh_(false),
      gate_(false) {
    updateOutput();
}

void TuringQuantizerEngine::init(
    float countsPerVolt,
    std::uint8_t probability,
    std::uint8_t length,
    std::size_t scaleIndex) {
    quantizer_.setCountsPerVolt(countsPerVolt);
    quantizer_.setOffsetCounts(0);
    quantizer_.setRootNote(0);
    quantizer_.setScaleIndex(scaleIndex);
    setProbability(probability);
    setLength(length);
    previousClockHigh_ = false;
    gate_ = false;
}

void TuringQuantizerEngine::clockTick(bool high) {
    const bool risingEdge = high && !previousClockHigh_;
    previousClockHigh_ = high;
    if (!risingEdge) {
        return;
    }

    const std::uint32_t randomValue = nextRandom();
    const std::uint8_t outgoing =
        static_cast<std::uint8_t>((shiftRegister_ >> (length_ - 1)) & 1u);
    std::uint8_t incoming = outgoing;

    if (probability_ <= 50) {
        const std::uint32_t randomizationPercent =
            static_cast<std::uint32_t>(probability_) * 2u;
        if (randomizationPercent == 100u ||
            randomValue % 100u < randomizationPercent) {
            incoming = static_cast<std::uint8_t>((randomValue >> 8) & 1u);
        }
    } else {
        const std::uint32_t inversionPercent =
            static_cast<std::uint32_t>(probability_ - 50u) * 2u;
        if (randomValue % 100u < inversionPercent) {
            incoming = static_cast<std::uint8_t>(outgoing ^ 1u);
        }
    }

    const std::uint32_t registerMask =
        (static_cast<std::uint32_t>(1u) << length_) - 1u;
    shiftRegister_ = static_cast<std::uint16_t>(
        ((static_cast<std::uint32_t>(shiftRegister_) << 1) | incoming) &
        registerMask);

    gate_ = gateDensity_ == 100 ||
        (gateDensity_ != 0 && nextRandom() % 100u < gateDensity_);
    updateOutput();
}

void TuringQuantizerEngine::onMidiMessage(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) {
    if ((status & 0xF0) == 0xB0) {
        onMidiControlChange(data1, data2);
    }
}

void TuringQuantizerEngine::setLength(std::uint8_t steps) {
    if (steps < kMinimumLength) {
        length_ = kMinimumLength;
    } else if (steps > kMaximumLength) {
        length_ = kMaximumLength;
    } else {
        length_ = steps;
    }

    const std::uint32_t registerMask =
        (static_cast<std::uint32_t>(1u) << length_) - 1u;
    shiftRegister_ = static_cast<std::uint16_t>(shiftRegister_ & registerMask);
    updateOutput();
}

void TuringQuantizerEngine::setProbability(std::uint8_t percent) {
    probability_ = clampPercent(percent);
}

void TuringQuantizerEngine::setGateDensity(std::uint8_t percent) {
    gateDensity_ = clampPercent(percent);
}

void TuringQuantizerEngine::setOctaveRange(std::uint8_t octaves) {
    if (octaves < 1) {
        octaveRange_ = 1;
    } else if (octaves > kMaximumOctaveRange) {
        octaveRange_ = kMaximumOctaveRange;
    } else {
        octaveRange_ = octaves;
    }
    updateOutput();
}

void TuringQuantizerEngine::setRandomSeed(std::uint32_t seed) {
    randomState_ = seed == 0 ? 1 : seed;
}

void TuringQuantizerEngine::onMidiControlChange(
    std::uint8_t control,
    std::uint8_t value) {
    const std::uint8_t normalizedValue = value & 0x7F;
    switch (control & 0x7F) {
    case 0x07:
        setProbability(static_cast<std::uint8_t>(
            static_cast<std::uint16_t>(normalizedValue) * 100u / 127u));
        break;
    case 0x08: {
        const std::size_t lastScale = quantizer_.getScaleCount() - 1;
        const std::size_t scaleIndex =
            static_cast<std::size_t>(normalizedValue) * lastScale / 127u;
        quantizer_.setScaleIndex(scaleIndex);
        updateOutput();
        break;
    }
    case 0x09:
        setLength(static_cast<std::uint8_t>(
            kMinimumLength +
            static_cast<std::uint16_t>(normalizedValue) * 14u / 127u));
        break;
    case 0x0A:
        setOctaveRange(static_cast<std::uint8_t>(
            1u + static_cast<std::uint16_t>(normalizedValue) * 7u / 127u));
        break;
    case 0x0B:
        quantizer_.setRootNote(static_cast<std::uint8_t>(
            static_cast<std::uint16_t>(normalizedValue) * 12u / 128u));
        updateOutput();
        break;
    default:
        break;
    }
}

std::uint8_t TuringQuantizerEngine::getLength() const {
    return length_;
}

std::uint8_t TuringQuantizerEngine::getProbability() const {
    return probability_;
}

std::uint8_t TuringQuantizerEngine::getGateDensity() const {
    return gateDensity_;
}

std::uint8_t TuringQuantizerEngine::getOctaveRange() const {
    return octaveRange_;
}

std::uint16_t TuringQuantizerEngine::getRegister() const {
    return shiftRegister_;
}

int TuringQuantizerEngine::getOutputSemitone() const {
    return quantizer_.quantizeSemitone(outputSemitone_);
}

std::uint16_t TuringQuantizerEngine::getOutputDacRaw() const {
    return quantizer_.semitoneToDacRaw(outputSemitone_);
}

std::uint16_t TuringQuantizerEngine::getCvRaw() const {
    return getOutputDacRaw();
}

bool TuringQuantizerEngine::getGate() const {
    return gate_;
}

Quantizer& TuringQuantizerEngine::getQuantizer() {
    return quantizer_;
}

const Quantizer& TuringQuantizerEngine::getQuantizer() const {
    return quantizer_;
}

std::uint32_t TuringQuantizerEngine::nextRandom() {
    std::uint32_t value = randomState_;
    value ^= value << 13;
    value ^= value >> 17;
    value ^= value << 5;
    randomState_ = value == 0 ? 1 : value;
    return randomState_;
}

void TuringQuantizerEngine::updateOutput() {
    const std::uint32_t rangeSemitones =
        static_cast<std::uint32_t>(octaveRange_) * 12u;
    const std::uint32_t noteOffset =
        static_cast<std::uint32_t>(shiftRegister_) * rangeSemitones /
        (static_cast<std::uint32_t>(1u) << length_);
    outputSemitone_ = kBaseNote + static_cast<int>(noteOffset);
}

} // namespace openmodular
