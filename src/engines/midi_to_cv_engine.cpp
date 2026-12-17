#include "midi_to_cv_engine.h"

#include <cmath>
#include <cstring>

namespace openmodular {

namespace {

constexpr std::int32_t kFixedOne = 65536;
constexpr std::uint16_t kCvRawMax = 65535;
constexpr std::int32_t kCvDefaultCountsPerSemitoneFixed =
    static_cast<std::int32_t>((13107.0f / 12.0f) * 65536.0f);

float clamp(float value, float minimum, float maximum) {
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

} // namespace

MidiToCvEngine::MidiToCvEngine()
    : noteStack_{},
      noteCount_(0),
      sampleRateHz_(1000.0f),
      portamentoSeconds_(0.0f),
      portamentoCoefficientQ16_(kFixedOne),
      pitchBendRangeSemitonesQ16_(2 * kFixedOne),
      pitchOffsetSemitonesQ16_(0),
      cvCountsPerSemitoneQ16_(kCvDefaultCountsPerSemitoneFixed),
      cvOffsetCounts_(0),
      midiChannel_(0),
      pitchBendQ16_(0),
      targetSemitonesQ16_(0),
      currentSemitonesQ16_(0),
      lastBaseSemitonesQ16_(0),
      cvRaw_(0),
      gate_(false),
      retriggerEnabled_(false),
      retriggerDurationSamples_(1),
      retriggerRemainingSamples_(0) {
}

MidiToCvEngine::MidiToCvEngine(
    float sampleRateHz,
    std::uint8_t midiChannel,
    float cvScaleCountsPerVolt,
    std::int32_t cvOffsetCounts)
    : MidiToCvEngine() {
    setSampleRate(sampleRateHz);
    setMidiChannel(midiChannel);
    setCvScaleCountsPerVolt(cvScaleCountsPerVolt);
    setCvOffsetCounts(cvOffsetCounts);
}

void MidiToCvEngine::init() {
    noteCount_ = 0;
    pitchBendQ16_ = 0;
    targetSemitonesQ16_ = 0;
    currentSemitonesQ16_ = 0;
    lastBaseSemitonesQ16_ = 0;
    cvRaw_ = 0;
    gate_ = false;
    retriggerRemainingSamples_ = 0;
}

bool MidiToCvEngine::acceptsChannel(std::uint8_t channel) const {
    return midiChannel_ == 0 || midiChannel_ == channel;
}

void MidiToCvEngine::setMidiChannel(std::uint8_t channel) {
    midiChannel_ =
        channel == 0 ? 0 : static_cast<std::uint8_t>(channel <= 16 ? channel : 16);
}

void MidiToCvEngine::setSampleRate(float sampleRateHz) {
    if (sampleRateHz > 0.0f) {
        sampleRateHz_ = sampleRateHz;
        updatePortamentoCoefficient();
    }
}

void MidiToCvEngine::setPortamentoSeconds(float seconds) {
    portamentoSeconds_ = seconds > 0.0f ? seconds : 0.0f;
    updatePortamentoCoefficient();
}

void MidiToCvEngine::updatePortamentoCoefficient() {
    if (portamentoSeconds_ <= 0.0f) {
        portamentoCoefficientQ16_ = kFixedOne;
        return;
    }

    const float timeConstant = portamentoSeconds_ * sampleRateHz_;
    const float coefficient = std::exp(-1.0f / timeConstant);
    const float clampedCoefficient =
        coefficient > 1.0f ? 1.0f : coefficient;
    portamentoCoefficientQ16_ =
        static_cast<std::int32_t>(clamp(
            clampedCoefficient * kFixedOne, 0.0f,
            static_cast<float>(kFixedOne)));
}

void MidiToCvEngine::setPitchBendRangeSemitones(float semitones) {
    if (semitones < 0.0f) {
        semitones = 0.0f;
    }
    pitchBendRangeSemitonesQ16_ =
        static_cast<std::int32_t>(semitones * kFixedOne);
}

void MidiToCvEngine::setRetriggerEnabled(bool enabled) {
    retriggerEnabled_ = enabled;
}

void MidiToCvEngine::setRetriggerDurationMilliseconds(float milliseconds) {
    if (milliseconds <= 0.0f) {
        retriggerDurationSamples_ = 1;
        return;
    }
    const float samples = milliseconds * 0.001f * sampleRateHz_;
    retriggerDurationSamples_ = static_cast<std::uint32_t>(clamp(
        samples, 1.0f, 4294967295.0f));
}

void MidiToCvEngine::setCvScaleCountsPerVolt(float countsPerVolt) {
    if (countsPerVolt < 0.0f) {
        countsPerVolt = 0.0f;
    }
    cvCountsPerSemitoneQ16_ =
        static_cast<std::int32_t>((countsPerVolt / 12.0f) * kFixedOne);
}

void MidiToCvEngine::setCvOffsetCounts(std::int32_t offsetCounts) {
    cvOffsetCounts_ = offsetCounts;
}

void MidiToCvEngine::setPitchOffsetSemitones(float semitones) {
    pitchOffsetSemitonesQ16_ =
        static_cast<std::int32_t>(semitones * kFixedOne);
}

void MidiToCvEngine::removeOldestNote() {
    if (noteCount_ == 0) {
        return;
    }
    for (std::uint8_t i = 1; i < noteCount_; ++i) {
        noteStack_[i - 1] = noteStack_[i];
    }
    --noteCount_;
}

void MidiToCvEngine::addNote(std::uint8_t note, std::uint8_t velocity) {
    if (noteCount_ == kMaxNotes) {
        removeOldestNote();
    }
    noteStack_[noteCount_] = {note, velocity};
    ++noteCount_;
}

void MidiToCvEngine::removeNote(std::uint8_t note) {
    for (std::uint8_t i = 0; i < noteCount_; ++i) {
        if (noteStack_[i].note == note) {
            for (std::uint8_t j = i + 1; j < noteCount_; ++j) {
                noteStack_[j - 1] = noteStack_[j];
            }
            --noteCount_;
            return;
        }
    }
}

std::uint8_t MidiToCvEngine::topNote() const {
    return noteCount_ == 0 ? 0 : noteStack_[noteCount_ - 1].note;
}

void MidiToCvEngine::noteOn(std::uint8_t note, std::uint8_t velocity) {
    removeNote(note);
    const bool wasGateHigh = gate_;
    addNote(note, velocity);

    gate_ = true;
    retriggerRemainingSamples_ = 0;
    if (retriggerEnabled_ && wasGateHigh) {
        retriggerRemainingSamples_ = retriggerDurationSamples_;
        gate_ = false;
    }
    targetSemitonesQ16_ = targetSemitonesQ16();
}

void MidiToCvEngine::noteOff(std::uint8_t note) {
    removeNote(note);
    if (noteCount_ == 0) {
        gate_ = false;
        retriggerRemainingSamples_ = 0;
        targetSemitonesQ16_ = lastBaseSemitonesQ16_ +
            pitchOffsetSemitonesQ16_ + pitchBendQ16_;
    } else {
        targetSemitonesQ16_ = targetSemitonesQ16();
    }
}

std::int32_t MidiToCvEngine::targetSemitonesQ16() const {
    std::int32_t baseSemitonesQ16;
    if (noteCount_ == 0) {
        baseSemitonesQ16 = lastBaseSemitonesQ16_;
    } else {
        const std::int32_t noteSemitones =
            static_cast<std::int32_t>(topNote()) - 36;
        baseSemitonesQ16 = noteSemitones * kFixedOne;
    }
    return baseSemitonesQ16 +
        pitchOffsetSemitonesQ16_ + pitchBendQ16_;
}

std::uint16_t MidiToCvEngine::voltageToRaw(
    std::int32_t semitonesQ16) const {
    const std::int64_t codeNumerator =
        static_cast<std::int64_t>(semitonesQ16) *
        cvCountsPerSemitoneQ16_;
    constexpr std::int64_t kFixedSquare =
        static_cast<std::int64_t>(kFixedOne) * kFixedOne;
    std::int64_t code =
        (codeNumerator >= 0
            ? codeNumerator + (kFixedSquare / 2)
            : codeNumerator - (kFixedSquare / 2)) /
        kFixedSquare +
        cvOffsetCounts_;
    if (code < 0) {
        code = 0;
    }
    if (code > kCvRawMax) {
        code = kCvRawMax;
    }
    return static_cast<std::uint16_t>(code);
}

float MidiToCvEngine::processSample(float input) {
    (void)input;

    if (retriggerRemainingSamples_ > 0) {
        --retriggerRemainingSamples_;
        gate_ = false;
        if (retriggerRemainingSamples_ == 0) {
            gate_ = noteCount_ > 0;
        }
    }

    targetSemitonesQ16_ = targetSemitonesQ16();
    if (portamentoSeconds_ <= 0.0f) {
        currentSemitonesQ16_ = targetSemitonesQ16_;
    } else {
        const std::int64_t difference =
            targetSemitonesQ16_ - currentSemitonesQ16_;
        currentSemitonesQ16_ += static_cast<std::int32_t>(
            (difference * portamentoCoefficientQ16_) / kFixedOne);
    }

    cvRaw_ = voltageToRaw(currentSemitonesQ16_);
    return static_cast<float>(cvRaw_) * 0.000015259022f;
}

void MidiToCvEngine::onMidiMessage(
    uint8_t status,
    uint8_t data1,
    uint8_t data2) {
    const std::uint8_t message = status & 0xF0;
    const std::uint8_t channel = (status & 0x0F) + 1;

    if (!acceptsChannel(channel)) {
        return;
    }

    if (message == 0x90 && data2 != 0) {
        noteOn(data1 & 0x7F, data2 & 0x7F);
        lastBaseSemitonesQ16_ =
            static_cast<std::int32_t>(topNote()) * kFixedOne -
            36 * kFixedOne;
    } else if (message == 0x80 ||
               (message == 0x90 && data2 == 0)) {
        noteOff(data1 & 0x7F);
    } else if (message == 0xE0) {
        const std::uint32_t bend =
            (static_cast<std::uint32_t>(data2 & 0x7F) << 7) |
            (data1 & 0x7F);
        const std::int32_t centeredBend =
            static_cast<std::int32_t>(bend) - 8192;
        pitchBendQ16_ =
            static_cast<std::int32_t>(
                static_cast<std::int64_t>(centeredBend) *
                pitchBendRangeSemitonesQ16_ / 8192);
        targetSemitonesQ16_ = targetSemitonesQ16();
    } else if (message == 0xB0 &&
               (data1 & 0x7F) == 123) {
        std::memset(noteStack_, 0, sizeof(noteStack_));
        noteCount_ = 0;
        gate_ = false;
        retriggerRemainingSamples_ = 0;
        targetSemitonesQ16_ = lastBaseSemitonesQ16_ +
            pitchOffsetSemitonesQ16_ + pitchBendQ16_;
    }
}

void MidiToCvEngine::updateParams(const SynthParams& params) {
    setPitchOffsetSemitones(params.pitch);
}

void MidiToCvEngine::drawUI() {
}

std::uint16_t MidiToCvEngine::getCvRaw() const {
    return cvRaw_;
}

bool MidiToCvEngine::getGate() const {
    return gate_;
}

} // namespace openmodular
