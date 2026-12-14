#include "midi_to_cv_engine.h"

namespace openmodular {

namespace {

constexpr float kMinimumPortamentoSeconds = 0.0f;
constexpr float kMinimumPitchBendRange = 0.0f;
constexpr std::uint16_t kCvRawMax = 65535;

float clamp(float value, float minimum, float maximum) {
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

float reciprocalApproximation(float value) {
    if (value > 1.0e30f) {
        return 0.0f;
    }

    float normalized = value;
    float scale = 1.0f;
    while (normalized >= 1.0f) {
        normalized *= 0.5f;
        scale *= 0.5f;
    }

    float reciprocal = 2.0f - normalized;
    reciprocal *= 2.0f - normalized * reciprocal;
    reciprocal *= 2.0f - normalized * reciprocal;
    reciprocal *= 2.0f - normalized * reciprocal;
    return reciprocal * scale;
}

} // namespace

MidiToCvEngine::MidiToCvEngine()
    : noteStack_{},
      noteCount_(0),
      sampleRateHz_(1000.0f),
      portamentoSeconds_(0.0f),
      portamentoCoefficient_(1.0f),
      pitchBendRangeSemitones_(2.0f),
      pitchOffsetSemitones_(0.0f),
      cvScaleCountsPerVolt_(13107.0f),
      cvOffsetCounts_(0),
      midiChannel_(0),
      pitchBend_(0.0f),
      targetSemitones_(0.0f),
      currentSemitones_(0.0f),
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
    pitchBend_ = 0.0f;
    targetSemitones_ = 0.0f;
    currentSemitones_ = 0.0f;
    cvRaw_ = 0;
    gate_ = false;
    retriggerRemainingSamples_ = 0;
    updatePortamentoCoefficient();
}

bool MidiToCvEngine::acceptsChannel(std::uint8_t channel) const {
    return midiChannel_ == 0 || midiChannel_ == channel;
}

void MidiToCvEngine::setMidiChannel(std::uint8_t channel) {
    midiChannel_ = channel == 0 ? 0 : static_cast<std::uint8_t>(clamp(
        static_cast<float>(channel), 1.0f, 16.0f));
}

void MidiToCvEngine::setSampleRate(float sampleRateHz) {
    if (sampleRateHz > 0.0f) {
        sampleRateHz_ = sampleRateHz;
        updatePortamentoCoefficient();
    }
}

void MidiToCvEngine::setPortamentoSeconds(float seconds) {
    portamentoSeconds_ = seconds > kMinimumPortamentoSeconds ? seconds : 0.0f;
    updatePortamentoCoefficient();
}

void MidiToCvEngine::updatePortamentoCoefficient() {
    if (portamentoSeconds_ <= kMinimumPortamentoSeconds) {
        portamentoCoefficient_ = 1.0f;
        return;
    }

    const float timeConstant = portamentoSeconds_ * sampleRateHz_;
    if (timeConstant > 1.0e19f) {
        portamentoCoefficient_ = 0.0f;
        return;
    }

    const float numerator = 6.0f * timeConstant + 1.0f;
    const float denominator =
        6.0f * timeConstant * timeConstant +
        4.0f * timeConstant + 1.0f;
    const float coefficient =
        numerator * reciprocalApproximation(denominator);
    portamentoCoefficient_ = coefficient > 1.0f ? 1.0f : coefficient;
}

void MidiToCvEngine::setPitchBendRangeSemitones(float semitones) {
    pitchBendRangeSemitones_ =
        semitones > kMinimumPitchBendRange ? semitones : 0.0f;
}

void MidiToCvEngine::setRetriggerEnabled(bool enabled) {
    retriggerEnabled_ = enabled;
}

void MidiToCvEngine::setRetriggerDurationMilliseconds(float milliseconds) {
    if (milliseconds <= 0.0f) {
        retriggerDurationSamples_ = 1;
        return;
    }

    const float samples =
        milliseconds * 0.001f * sampleRateHz_;
    retriggerDurationSamples_ = static_cast<std::uint32_t>(clamp(
        samples, 1.0f, 4294967295.0f));
}

void MidiToCvEngine::setCvScaleCountsPerVolt(float countsPerVolt) {
    cvScaleCountsPerVolt_ = countsPerVolt;
}

void MidiToCvEngine::setCvOffsetCounts(std::int32_t offsetCounts) {
    cvOffsetCounts_ = offsetCounts;
}

void MidiToCvEngine::setPitchOffsetSemitones(float semitones) {
    pitchOffsetSemitones_ = semitones;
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
    if (noteCount_ == 0) {
        return 0;
    }
    return noteStack_[noteCount_ - 1].note;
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

    targetSemitones_ = targetSemitones();
}

void MidiToCvEngine::noteOff(std::uint8_t note) {
    removeNote(note);
    if (noteCount_ == 0) {
        gate_ = false;
        retriggerRemainingSamples_ = 0;
    } else {
        targetSemitones_ = targetSemitones();
    }
}

float MidiToCvEngine::targetSemitones() const {
    if (noteCount_ == 0) {
        return currentSemitones_;
    }

    const float noteSemitones =
        static_cast<float>(topNote()) - 36.0f;
    return noteSemitones + pitchOffsetSemitones_ + pitchBend_;
}

std::uint16_t MidiToCvEngine::voltageToRaw(float volts) const {
    float code = volts * cvScaleCountsPerVolt_ +
        static_cast<float>(cvOffsetCounts_);
    code = clamp(code, 0.0f, static_cast<float>(kCvRawMax));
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

    targetSemitones_ = targetSemitones();

    if (portamentoSeconds_ <= 0.0f) {
        currentSemitones_ = targetSemitones_;
    } else {
        currentSemitones_ +=
            (targetSemitones_ - currentSemitones_) * portamentoCoefficient_;
    }

    const float volts = currentSemitones_ * 0.083333336f;
    cvRaw_ = voltageToRaw(volts);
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
    } else if (message == 0x80 ||
               (message == 0x90 && data2 == 0)) {
        noteOff(data1 & 0x7F);
    } else if (message == 0xE0) {
        const std::uint32_t bend =
            (static_cast<std::uint32_t>(data2 & 0x7F) << 7) |
            (data1 & 0x7F);
        const float normalized =
            static_cast<float>(bend) * 0.00012207031f - 1.0f;
        pitchBend_ = normalized * pitchBendRangeSemitones_;
        targetSemitones_ = targetSemitones();
    } else if (message == 0xB0 &&
               (data1 & 0x7F) == 123) {
        init();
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
