#pragma once

#include <cstddef>
#include <cstdint>

#include <braids/macro_oscillator.h>

namespace openmodular {

class BraidsEngine {
public:
    void init(float sampleRate);
    void setShape(std::uint8_t shape);
    void setTimbre(std::int16_t timbre);
    void setColor(std::int16_t color);
    void onMidiMessage(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2);
    void renderBlock(std::uint16_t* outBuffer, std::size_t size);
    bool getGate() const;
    std::uint32_t getLastRenderTimeUs() const;
    std::uint32_t getMaxRenderTimeUs(std::uint8_t algorithm) const;

private:
    static std::int16_t clampParameter(std::int32_t value);
    void updatePitch();
    void updateParameters();
    void updateEnvelopeDecayRate();

    braids::MacroOscillator oscillator_;
    std::int16_t pitch_ = 60 << 7;
    std::uint8_t shape_ = braids::MACRO_OSC_SHAPE_CSAW;
    std::int16_t timbre_ = 0;
    std::int16_t color_ = 0;
    std::int16_t timbreModulation_ = 0;
    std::int16_t colorModulation_ = 0;
    std::int16_t pitchBend_ = 0;
    std::int8_t octaveTranspose_ = 0;
    std::uint16_t envelopeLevel_ = 0;
    std::uint8_t envelopeDecay_ = 8;
    std::uint32_t sampleRateHz_ = 0;
    std::uint32_t envelopeDecayRateQ16_ = 0;
    std::uint32_t envelopeDecayRemainderQ16_ = 0;
    std::uint8_t activeNotes_[128]{};
    std::uint8_t activeNoteCount_ = 0;
    bool initialized_ = false;
    bool gate_ = false;
    std::uint32_t lastRenderTimeUs_ = 0;
    std::uint32_t maxRenderTimeUs_[48]{};
};

} // namespace openmodular
