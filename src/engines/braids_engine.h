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

private:
    static std::int16_t clampParameter(std::int16_t value);

    braids::MacroOscillator oscillator_;
    std::uint16_t pitch_ = 60U << 7;
    std::uint8_t shape_ = braids::MACRO_OSC_SHAPE_CSAW;
    std::int16_t timbre_ = 0;
    std::int16_t color_ = 0;
    std::uint8_t activeNotes_[128]{};
    std::uint8_t activeNoteCount_ = 0;
    bool initialized_ = false;
    bool gate_ = false;
};

} // namespace openmodular
