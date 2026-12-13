#pragma once

#include <cstdint>

#include "synth_engine.h"

namespace openmodular {

class MidiToCvEngine : public SynthEngine {
public:
    static constexpr std::uint8_t kMaxNotes = 8;

    MidiToCvEngine();
    explicit MidiToCvEngine(
        float sampleRateHz,
        std::uint8_t midiChannel = 0,
        float cvScaleCountsPerVolt = 65535.0f,
        std::int32_t cvOffsetCounts = 0);

    void init() override;
    float processSample(float input) override;
    void onMidiMessage(uint8_t status, uint8_t data1, uint8_t data2) override;
    void updateParams(const SynthParams& params) override;
    void drawUI() override;

    void setMidiChannel(std::uint8_t midiChannel);
    void setSampleRate(float sampleRateHz);
    void setPortamentoSeconds(float seconds);
    void setPitchBendRangeSemitones(float semitones);
    void setRetriggerEnabled(bool enabled);
    void setRetriggerDurationMilliseconds(float milliseconds);
    void setCvScaleCountsPerVolt(float countsPerVolt);
    void setCvOffsetCounts(std::int32_t offsetCounts);
    void setPitchOffsetSemitones(float semitones);

    std::uint16_t getCvRaw() const;
    bool getGate() const;

private:
    struct NoteEntry {
        std::uint8_t note;
        std::uint8_t velocity;
    };

    bool acceptsChannel(std::uint8_t midiChannel) const;
    void noteOn(std::uint8_t note, std::uint8_t velocity);
    void noteOff(std::uint8_t note);
    void addNote(std::uint8_t note, std::uint8_t velocity);
    void removeNote(std::uint8_t note);
    void removeOldestNote();
    std::uint8_t topNote() const;
    float targetSemitones() const;
    std::uint16_t voltageToRaw(float volts) const;
    void updatePortamentoCoefficient();

    NoteEntry noteStack_[kMaxNotes]{};
    std::uint8_t noteCount_;

    float sampleRateHz_;
    float portamentoSeconds_;
    float portamentoCoefficient_;
    float pitchBendRangeSemitones_;
    float pitchOffsetSemitones_;
    float cvScaleCountsPerVolt_;
    std::int32_t cvOffsetCounts_;
    std::uint8_t midiChannel_;

    float pitchBend_;
    float targetSemitones_;
    float currentSemitones_;
    std::uint16_t cvRaw_;
    bool gate_;

    bool retriggerEnabled_;
    std::uint32_t retriggerDurationSamples_;
    std::uint32_t retriggerRemainingSamples_;
};

} // namespace openmodular
