#include "braids_engine.h"

#include <cstring>
#include <pico/time.h>

namespace openmodular {

namespace {

constexpr std::size_t kRenderChunkSize = 32;
constexpr std::uint16_t kPcmSilence = 32768;

} // namespace

void BraidsEngine::init(float sampleRate) {
    std::memset(&oscillator_, 0, sizeof(oscillator_));
    oscillator_.Init(sampleRate);
    sampleRateHz_ = static_cast<std::uint32_t>(sampleRate);
    updateEnvelopeDecayRate();
    oscillator_.set_shape(static_cast<braids::MacroOscillatorShape>(shape_));
    envelopeLevel_ = 0;
    envelopeDecayRemainderQ16_ = 0;
    initialized_ = true;
    updatePitch();
    updateParameters();
    std::memset(activeNotes_, 0, sizeof(activeNotes_));
    activeNoteCount_ = 0;
    gate_ = false;
    lastRenderTimeUs_ = 0;
    std::memset(maxRenderTimeUs_, 0, sizeof(maxRenderTimeUs_));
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

std::int16_t BraidsEngine::clampParameter(std::int32_t value) {
    if (value < 0) {
        return 0;
    }
    if (value > 32767) {
        return 32767;
    }
    return value;
}

void BraidsEngine::updatePitch() {
    if (initialized_) {
        const std::int32_t pitch =
            static_cast<std::int32_t>(pitch_) +
            static_cast<std::int32_t>(octaveTranspose_) * 12 * 128 +
            pitchBend_;
        oscillator_.set_pitch(static_cast<std::int16_t>(pitch));
    }
}

void BraidsEngine::updateParameters() {
    if (initialized_) {
        const std::int32_t timbreModulation =
            static_cast<std::int32_t>(timbreModulation_) * envelopeLevel_ /
            32767;
        const std::int32_t colorModulation =
            static_cast<std::int32_t>(colorModulation_) * envelopeLevel_ /
            32767;
        oscillator_.set_parameters(
            clampParameter(static_cast<std::int32_t>(timbre_) +
                           timbreModulation),
            clampParameter(static_cast<std::int32_t>(color_) +
                           colorModulation));
    }
}

void BraidsEngine::updateEnvelopeDecayRate() {
    if (sampleRateHz_ == 0) {
        envelopeDecayRateQ16_ = 0;
        return;
    }

    const std::uint32_t durationMs =
        50U + static_cast<std::uint32_t>(envelopeDecay_) * 100U;
    const std::uint64_t durationSamples =
        static_cast<std::uint64_t>(sampleRateHz_) * durationMs / 1000U;
    envelopeDecayRateQ16_ = static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(32767U) << 16) /
        (durationSamples == 0 ? 1 : durationSamples));
}

void BraidsEngine::setTimbre(std::int16_t timbre) {
    timbre_ = clampParameter(timbre);
    updateParameters();
}

void BraidsEngine::setColor(std::int16_t color) {
    color_ = clampParameter(color);
    updateParameters();
}

void BraidsEngine::setMidiChannel(std::uint8_t channel) {
    midiChannel_ =
        channel == 0 ? 0 : static_cast<std::uint8_t>(channel <= 16 ? channel : 16);
}

bool BraidsEngine::acceptsChannel(std::uint8_t channel) const {
    return midiChannel_ == 0 || midiChannel_ == channel;
}

void BraidsEngine::clearActiveNotes() {
    std::memset(activeNotes_, 0, sizeof(activeNotes_));
    activeNoteCount_ = 0;
    gate_ = false;
}

void BraidsEngine::clearSound() {
    clearActiveNotes();
    envelopeLevel_ = 0;
    envelopeDecayRemainderQ16_ = 0;
    updateParameters();
}

void BraidsEngine::onMidiMessage(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) {
    const std::uint8_t message = status & 0xF0;
    const std::uint8_t channel = (status & 0x0F) + 1;

    if (!acceptsChannel(channel)) {
        return;
    }

    if (message == 0x90 && data2 != 0) {
        const std::uint8_t note = data1 & 0x7F;
        pitch_ = static_cast<std::int16_t>(note) << 7;
        if (activeNotes_[note] == 0) {
            activeNotes_[note] = 1;
            ++activeNoteCount_;
        }
        if (initialized_) {
            updatePitch();
            envelopeLevel_ = 32767;
            envelopeDecayRemainderQ16_ = 0;
            updateParameters();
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
    } else if (message == 0xE0) {
        const std::uint16_t bend =
            (static_cast<std::uint16_t>(data2 & 0x7F) << 7) |
            (data1 & 0x7F);
        const std::int32_t centeredBend =
            static_cast<std::int32_t>(bend) - 8192;
        pitchBend_ = static_cast<std::int16_t>(
            centeredBend < 0
                ? centeredBend * 256 / 8192
                : centeredBend * 256 / 8191);
        updatePitch();
    } else if (message == 0xB0) {
        switch (data1 & 0x7F) {
        case BraidsMidiCc::kShape:
            setShape(static_cast<std::uint8_t>(
                (static_cast<std::uint16_t>(data2 & 0x7F) * 47U) >> 7));
            break;
        case BraidsMidiCc::kTimbre:
            setTimbre(static_cast<std::int16_t>(
                static_cast<std::uint32_t>(data2 & 0x7F) * 32767U / 127U));
            break;
        case BraidsMidiCc::kColor:
            setColor(static_cast<std::int16_t>(
                static_cast<std::uint32_t>(data2 & 0x7F) * 32767U / 127U));
            break;
        case BraidsMidiCc::kEnvelopeDecay:
            envelopeDecay_ = (data2 & 0x7F) >> 3;
            updateEnvelopeDecayRate();
            break;
        case BraidsMidiCc::kTimbreModulation:
            timbreModulation_ = static_cast<std::int16_t>(
                static_cast<std::uint32_t>(data2 & 0x7F) * 32767U / 127U);
            updateParameters();
            break;
        case BraidsMidiCc::kColorModulation:
            colorModulation_ = static_cast<std::int16_t>(
                static_cast<std::uint32_t>(data2 & 0x7F) * 32767U / 127U);
            updateParameters();
            break;
        case BraidsMidiCc::kOctaveTranspose: {
            const std::uint8_t value = data2 & 0x7F;
            octaveTranspose_ =
                value <= 25 ? -24
                : value <= 50 ? -12
                : value <= 76 ? 0
                : value <= 101 ? 12
                               : 24;
            updatePitch();
            break;
        }
        case BraidsMidiCc::kAllSoundOff:
            clearSound();
            break;
        case BraidsMidiCc::kAllNotesOff:
            clearActiveNotes();
            break;
        default:
            break;
        }
    }
}

void BraidsEngine::renderBlock(
    std::uint16_t* outBuffer,
    std::size_t size) {
    const std::uint32_t startUs = time_us_32();
    if (!initialized_) {
        for (std::size_t i = 0; i < size; ++i) {
            outBuffer[i] = kPcmSilence;
        }
        lastRenderTimeUs_ =
            time_us_32() - startUs;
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

    if (envelopeLevel_ != 0) {
        const std::uint64_t decayQ16 =
            static_cast<std::uint64_t>(envelopeDecayRateQ16_) * size +
            envelopeDecayRemainderQ16_;
        const std::uint32_t decay =
            static_cast<std::uint32_t>(decayQ16 >> 16);
        envelopeDecayRemainderQ16_ =
            static_cast<std::uint32_t>(decayQ16 & 0xFFFFU);
        if (decay >= envelopeLevel_) {
            envelopeLevel_ = 0;
            envelopeDecayRemainderQ16_ = 0;
        } else {
            envelopeLevel_ -= static_cast<std::uint16_t>(decay);
        }
        updateParameters();
    }

    lastRenderTimeUs_ = time_us_32() - startUs;
    if (shape_ < sizeof(maxRenderTimeUs_) /
                 sizeof(maxRenderTimeUs_[0])) {
        if (lastRenderTimeUs_ > maxRenderTimeUs_[shape_]) {
            maxRenderTimeUs_[shape_] = lastRenderTimeUs_;
        }
    }
}

bool BraidsEngine::getGate() const {
    return gate_;
}

std::uint32_t BraidsEngine::getLastRenderTimeUs() const {
    return lastRenderTimeUs_;
}

std::uint32_t BraidsEngine::getMaxRenderTimeUs(
    std::uint8_t algorithm) const {
    if (algorithm >= sizeof(maxRenderTimeUs_) /
                         sizeof(maxRenderTimeUs_[0])) {
        return 0;
    }
    return maxRenderTimeUs_[algorithm];
}

} // namespace openmodular
