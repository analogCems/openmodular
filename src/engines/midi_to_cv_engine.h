#pragma once

#include <cstdint>

#include "../app/shared_state.h"

namespace openmodular {

class alignas(4) MidiToCvEngine {
public:
    static constexpr std::uint8_t kMaxNotes = 8;

    MidiToCvEngine();
    explicit MidiToCvEngine(
        float sampleRateHz,
        std::uint8_t midiChannel = 0,
        float cvScaleCountsPerVolt = 13107.0f,
        std::int32_t cvOffsetCounts = 0);

    void init();
    float processSample(float input);
    void onMidiMessage(uint8_t status, uint8_t data1, uint8_t data2);
    void updateParams(const SynthParams& params);
    void drawUI();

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
    std::int32_t targetSemitonesQ16() const;
    std::uint16_t voltageToRaw(std::int32_t semitonesQ16) const;
    void updatePortamentoCoefficient();

    NoteEntry noteStack_[kMaxNotes]{};
    std::uint8_t noteCount_;

    float sampleRateHz_;
    float portamentoSeconds_;
    std::int32_t portamentoCoefficientQ16_;
    std::int32_t pitchBendRangeSemitonesQ16_;
    std::int32_t pitchOffsetSemitonesQ16_;
    std::int32_t cvCountsPerSemitoneQ16_;
    std::int32_t cvOffsetCounts_;
    std::uint8_t midiChannel_;

    std::int32_t pitchBendQ16_;
    std::int32_t targetSemitonesQ16_;
    std::int32_t currentSemitonesQ16_;
    std::int32_t lastBaseSemitonesQ16_;
    std::uint16_t cvRaw_;
    bool gate_;

    bool retriggerEnabled_;
    std::uint32_t retriggerDurationSamples_;
    std::uint32_t retriggerRemainingSamples_;
};

} // namespace openmodular
