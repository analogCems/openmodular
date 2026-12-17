#pragma once

#include <cstddef>
#include <cstdint>

#include "quantizer.h"

namespace openmodular {

class TuringQuantizerEngine {
public:
    explicit TuringQuantizerEngine(std::uint32_t seed = 0x6D2B79F5u);

    void init(
        float countsPerVolt,
        std::uint8_t probability,
        std::uint8_t length,
        std::size_t scaleIndex);
    void clockTick(bool high);
    void onMidiMessage(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2);
    void setLength(std::uint8_t steps);
    void setProbability(std::uint8_t percent);
    void setGateDensity(std::uint8_t percent);
    void setOctaveRange(std::uint8_t octaves);
    void setRandomSeed(std::uint32_t seed);
    void onMidiControlChange(std::uint8_t control, std::uint8_t value);

    std::uint8_t getLength() const;
    std::uint8_t getProbability() const;
    std::uint8_t getGateDensity() const;
    std::uint8_t getOctaveRange() const;
    std::uint16_t getRegister() const;
    int getOutputSemitone() const;
    std::uint16_t getOutputDacRaw() const;
    std::uint16_t getCvRaw() const;
    bool getGate() const;
    Quantizer& getQuantizer();
    const Quantizer& getQuantizer() const;

private:
    std::uint32_t nextRandom();
    void updateOutput();

    Quantizer quantizer_;
    std::uint32_t randomState_;
    std::uint16_t shiftRegister_;
    std::uint8_t length_;
    std::uint8_t probability_;
    std::uint8_t gateDensity_;
    std::uint8_t octaveRange_;
    int outputSemitone_;
    bool previousClockHigh_;
    bool gate_;
};

} // namespace openmodular
