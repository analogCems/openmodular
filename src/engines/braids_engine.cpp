#include "braids_engine.h"

#include <cstring>

namespace openmodular {

namespace {

constexpr std::size_t kRenderChunkSize = 32;
constexpr std::uint16_t kPcmSilence = 32768;

} // namespace

void BraidsEngine::init(float sampleRate) {
    std::memset(&oscillator_, 0, sizeof(oscillator_));
    oscillator_.Init(sampleRate);
    oscillator_.set_pitch(static_cast<std::int16_t>(pitch_));
    oscillator_.set_parameters(timbre_, color_);
    oscillator_.set_shape(static_cast<braids::MacroOscillatorShape>(shape_));
    initialized_ = true;
    std::memset(activeNotes_, 0, sizeof(activeNotes_));
    activeNoteCount_ = 0;
    gate_ = false;
}

void BraidsEngine::setShape(std::uint8_t shape) {
    const std::uint8_t shapeCount =
        static_cast<std::uint8_t>(braids::MACRO_OSC_SHAPE_LAST);
    shape_ = shape % shapeCount;
    if (initialized_) {
        oscillator_.set_shape(
            static_cast<braids::MacroOscillatorShape>(shape_));
    }
}

std::int16_t BraidsEngine::clampParameter(std::int16_t value) {
    if (value < 0) {
        return 0;
    }
    if (value > 32767) {
        return 32767;
    }
    return value;
}

void BraidsEngine::setTimbre(std::int16_t timbre) {
    timbre_ = clampParameter(timbre);
    if (initialized_) {
        oscillator_.set_parameters(timbre_, color_);
    }
}

void BraidsEngine::setColor(std::int16_t color) {
    color_ = clampParameter(color);
    if (initialized_) {
        oscillator_.set_parameters(timbre_, color_);
    }
}

void BraidsEngine::onMidiMessage(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) {
    const std::uint8_t message = status & 0xF0;
    if (message == 0x90 && data2 != 0) {
        const std::uint8_t note = data1 & 0x7F;
        pitch_ = static_cast<std::uint16_t>(note) << 7;
        if (activeNotes_[note] == 0) {
            activeNotes_[note] = 1;
            ++activeNoteCount_;
        }
        if (initialized_) {
            oscillator_.set_pitch(static_cast<std::int16_t>(pitch_));
            oscillator_.Strike();
        }
        gate_ = activeNoteCount_ > 0;
    } else if (message == 0x80 || (message == 0x90 && data2 == 0)) {
        const std::uint8_t note = data1 & 0x7F;
        if (activeNotes_[note] != 0) {
            activeNotes_[note] = 0;
            --activeNoteCount_;
        }
        gate_ = activeNoteCount_ > 0;
    } else if (message == 0xB0 && (data1 & 0x7F) == 123) {
        std::memset(activeNotes_, 0, sizeof(activeNotes_));
        activeNoteCount_ = 0;
        gate_ = false;
    }
}

void BraidsEngine::renderBlock(
    std::uint16_t* outBuffer,
    std::size_t size) {
    if (!initialized_) {
        for (std::size_t i = 0; i < size; ++i) {
            outBuffer[i] = kPcmSilence;
        }
        return;
    }

    std::uint8_t syncBuffer[kRenderChunkSize] = {};
    std::int16_t sampleBuffer[kRenderChunkSize];
    std::size_t rendered = 0;
    while (rendered < size) {
        const std::size_t chunkSize =
            size - rendered < kRenderChunkSize
                ? size - rendered
                : kRenderChunkSize;
        oscillator_.Render(syncBuffer, sampleBuffer, chunkSize);
        for (std::size_t i = 0; i < chunkSize; ++i) {
            outBuffer[rendered + i] = static_cast<std::uint16_t>(
                static_cast<std::int32_t>(sampleBuffer[i]) + 32768);
        }
        rendered += chunkSize;
    }
}

bool BraidsEngine::getGate() const {
    return gate_;
}

} // namespace openmodular
