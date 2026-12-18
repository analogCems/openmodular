#pragma once

#include <cstddef>
#include <cstdint>

#include "noise_engine.h"

namespace openmodular {

enum class VoiceId : std::uint8_t {
    Kick = 0,
    Snare,
    Clap,
    ClosedHat,
    OpenHat,
    Cymbal,
    Count
};

enum class DrumParam : std::uint8_t {
    Freq = 0,
    Pitch = Freq,
    Decay,
    Punch,
    Snappy,
    Spread,
    Tone,
    MetallicMix,
    NoiseType
};

enum class CymbalMode : std::uint8_t {
    Crash = 0,
    Ride
};

class MinimalDrumEngine {
public:
    static constexpr std::uint32_t kSampleRateHz = 48000;
    static constexpr std::uint8_t kVoiceCount =
        static_cast<std::uint8_t>(VoiceId::Count);

    MinimalDrumEngine();

    void init();
    void triggerVoice(VoiceId voice, std::uint8_t velocity);
    void setVoiceParam(VoiceId voice, DrumParam param, std::uint8_t value);
    void setDrift(std::uint8_t percent);
    void setCymbalMode(CymbalMode mode);
    void onMidiMessage(
        std::uint8_t status,
        std::uint8_t data1,
        std::uint8_t data2);

    std::int16_t renderSample();
    void renderBlock(std::int16_t* outBuffer, std::size_t size);

private:
    struct SvfCoefficients {
        std::int32_t a1 = 0;
        std::int32_t a2 = 0;
        std::int32_t a3 = 0;
        std::int32_t dampingQ15 = 0;
    };

    struct SvfOutput {
        std::int32_t lowpass = 0;
        std::int32_t bandpass = 0;
        std::int32_t highpass = 0;
    };

    struct SvfState {
        std::int32_t integrator1 = 0;
        std::int32_t integrator2 = 0;
    };

    struct VoiceParameters {
        std::uint8_t freq = 64;
        std::uint8_t decay = 64;
        std::uint8_t punch = 80;
        std::uint8_t snappy = 127;
        std::uint8_t spread = 64;
        std::uint8_t tone = 80;
        std::uint8_t metallicMix = 80;
        SvfCoefficients filterA{};
        SvfCoefficients filterB{};
    };

    struct VoiceState {
        std::uint32_t phaseA = 0;
        std::uint32_t phaseB = 0;
        std::uint32_t samplesSinceTrigger = 0;
        std::uint32_t envelope = 0;
        std::uint32_t envelopeFine = 0;
        std::uint32_t decayCoefficientQ32 = 0;
        bool attacking = true;
        std::uint32_t clapDecayCoefficientQ16 = 0;
        std::uint32_t tonalEnvelope = 0;
        std::uint32_t tonalDecayCoefficientQ16 = 0;
        std::uint32_t tonalSecondEnvelope = 0;
        std::uint32_t tonalSecondDecayCoefficientQ16 = 0;
        std::uint32_t pitchEnvelope = 0;
        std::uint32_t pitchDecayCoefficientQ16 = 0;
        std::uint32_t transientEnvelope = 0;
        std::uint32_t transientDecayCoefficientQ16 = 0;
        std::uint32_t clapEnvelopes[3]{};
        bool active = false;
        std::uint8_t pitchControl = 64;
        SvfState filterA{};
        SvfState filterB{};
        std::int32_t lowpassA = 0;
        std::int32_t lowpassB = 0;
        std::int32_t velocityGain = 0;
        std::uint32_t clapSpacing = 0;
    };

    static bool isValidVoice(VoiceId voice);
    static std::uint8_t clampMidiValue(std::int32_t value);
    static std::int16_t sineSample(std::uint32_t phase);
    static std::int32_t lowpass(
        std::int32_t previous,
        std::int32_t input,
        std::uint16_t coefficientQ15);
    static SvfCoefficients makeSvfCoefficients(
        std::uint32_t frequencyHz,
        std::int32_t dampingQ15);
    static SvfOutput processSvf(
        SvfState& state,
        const SvfCoefficients& coefficients,
        std::int32_t input);
    static std::uint32_t frequencyIncrement(std::uint32_t frequencyQ8);
    static std::uint32_t decayCoefficientQ16(std::uint32_t durationMs);
    static std::uint32_t decayCoefficientQ32(std::uint32_t durationMs);
    static std::uint32_t decayDurationMs(
        VoiceId voice,
        std::uint8_t decay,
        CymbalMode cymbalMode);
    static std::uint32_t multiplyEnvelopeQ16(
        std::uint32_t envelope,
        std::uint32_t coefficientQ16);

    std::int16_t renderVoice(VoiceId voice);
    void triggerChoke(VoiceId voice);
    void updateEnvelope(VoiceState& state);
    void updateFilterCoefficients(VoiceId voice);
    std::int32_t nextRandom();

    VoiceParameters parameters_[kVoiceCount]{};
    VoiceState states_[kVoiceCount]{};
    NoiseEngine noiseEngines_[kVoiceCount];
    std::uint32_t randomState_ = 0xC8013EA4U;
    std::uint8_t drift_ = 0;
    NoiseType selectedNoiseType_ = NoiseType::White;
    CymbalMode cymbalMode_ = CymbalMode::Crash;
};

} // namespace openmodular
