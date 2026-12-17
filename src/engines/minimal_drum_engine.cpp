#include "minimal_drum_engine.h"

namespace openmodular {

namespace {

constexpr std::uint32_t kPhaseIncrementPerHz = 89478;
constexpr std::uint16_t kFilterCoefficientMinQ15 = 512;
constexpr std::uint16_t kFilterCoefficientRangeQ15 = 23000;
constexpr std::uint32_t kChokeSamples = 240;

std::int32_t multiplyQ15(std::int32_t value, std::int32_t gainQ15) {
    return (value * gainQ15) >> 15;
}

std::int32_t scaleByEnvelope(std::int32_t sample, std::int32_t envelope) {
    return multiplyQ15(sample, envelope);
}

} // namespace

MinimalDrumEngine::MinimalDrumEngine() {
    init();
}

void MinimalDrumEngine::init() {
    randomState_ = 0xC8013EA4U;
    for (std::uint8_t i = 0; i < kVoiceCount; ++i) {
        states_[i] = VoiceState{};
        noiseEngines_[i].init(
            0x9E3779B9U ^ (static_cast<std::uint32_t>(i) * 0x85EBCA6BU));
        noiseEngines_[i].setType(
            i == static_cast<std::uint8_t>(VoiceId::Cymbal)
                ? NoiseType::Metallic808
                : selectedNoiseType_);
    }
}

bool MinimalDrumEngine::isValidVoice(VoiceId voice) {
    return static_cast<std::uint8_t>(voice) < kVoiceCount;
}

std::uint8_t MinimalDrumEngine::clampMidiValue(std::int32_t value) {
    if (value < 0) {
        return 0;
    }
    return value > 127 ? 127 : static_cast<std::uint8_t>(value);
}

std::int16_t MinimalDrumEngine::sineSample(std::uint32_t phase) {
    const std::uint16_t halfPhase =
        static_cast<std::uint16_t>((phase >> 15) & 0xFFFFU);
    const std::int32_t x = halfPhase & 0x7FFF;
    const std::int32_t parabola = (x * (32767 - x) * 4) / 32767;
    return (phase & 0x80000000U) != 0
        ? static_cast<std::int16_t>(-parabola)
        : static_cast<std::int16_t>(parabola);
}

std::int32_t MinimalDrumEngine::lowpass(
    std::int32_t previous,
    std::int32_t input,
    std::uint16_t coefficientQ15) {
    return previous +
        (((input - previous) * static_cast<std::int32_t>(coefficientQ15)) >>
         15);
}

std::uint32_t MinimalDrumEngine::frequencyIncrement(
    std::uint32_t frequencyHz) {
    return frequencyHz * kPhaseIncrementPerHz;
}

std::uint32_t MinimalDrumEngine::decayDurationMs(
    VoiceId voice,
    std::uint8_t decay) {
    switch (voice) {
    case VoiceId::Kick:
        return 60U + static_cast<std::uint32_t>(decay) * 12U;
    case VoiceId::Snare:
        return 40U + static_cast<std::uint32_t>(decay) * 8U;
    case VoiceId::Clap:
        return 30U + static_cast<std::uint32_t>(decay) * 6U;
    case VoiceId::ClosedHat:
        return 10U + static_cast<std::uint32_t>(decay) * 2U;
    case VoiceId::OpenHat:
        return 100U + static_cast<std::uint32_t>(decay) * 30U;
    case VoiceId::Cymbal:
        return 150U + static_cast<std::uint32_t>(decay) * 40U;
    case VoiceId::Count:
        break;
    }
    return 1;
}

void MinimalDrumEngine::setVoiceParam(
    VoiceId voice,
    DrumParam param,
    std::uint8_t value) {
    if (!isValidVoice(voice)) {
        return;
    }
    value = clampMidiValue(value);

    VoiceParameters& parameters = parameters_[static_cast<std::uint8_t>(voice)];
    switch (param) {
    case DrumParam::Pitch:
        parameters.pitch = value;
        break;
    case DrumParam::Decay:
        parameters.decay = value;
        break;
    case DrumParam::Punch:
        parameters.punch = value;
        break;
    case DrumParam::Snappy:
        parameters.snappy = value;
        break;
    case DrumParam::Spread:
        parameters.spread = value;
        break;
    case DrumParam::Tone:
        parameters.tone = value;
        break;
    case DrumParam::MetallicMix:
        parameters.metallicMix = value;
        break;
    case DrumParam::NoiseType: {
        const std::uint8_t typeIndex = value < 127
            ? static_cast<std::uint8_t>(
                  static_cast<std::uint16_t>(value) * 5U / 128U)
            : 4;
        noiseEngines_[static_cast<std::uint8_t>(voice)].setType(
            static_cast<openmodular::NoiseType>(typeIndex));
        break;
    }
    }
}

void MinimalDrumEngine::setDrift(std::uint8_t percent) {
    drift_ = percent > 100 ? 100 : percent;
}

void MinimalDrumEngine::setCymbalMode(CymbalMode mode) {
    if (mode == CymbalMode::Crash || mode == CymbalMode::Ride) {
        cymbalMode_ = mode;
    }
}

std::int32_t MinimalDrumEngine::nextRandom() {
    randomState_ ^= randomState_ << 13;
    randomState_ ^= randomState_ >> 17;
    randomState_ ^= randomState_ << 5;
    return static_cast<std::int32_t>(randomState_ >> 16) - 32768;
}

void MinimalDrumEngine::triggerVoice(VoiceId voice, std::uint8_t velocity) {
    if (!isValidVoice(voice) || velocity == 0) {
        return;
    }

    const std::uint8_t index = static_cast<std::uint8_t>(voice);
    const VoiceParameters& parameters = parameters_[index];
    VoiceState& state = states_[index];
    state = VoiceState{};
    state.envelope = 32767;
    state.velocityGain =
        static_cast<std::int32_t>(velocity) * 32767 / 127;

    const std::int32_t random = nextRandom();
    const std::int32_t pitchVariation =
        random * drift_ / 100 / 4096;
    const std::int32_t decayVariation =
        random * drift_ / 100 / 2048;
    const std::uint8_t adjustedDecay = clampMidiValue(
        static_cast<std::int32_t>(parameters.decay) + decayVariation);
    const std::uint32_t durationMs = decayDurationMs(voice, adjustedDecay);
    const std::uint32_t velocityScaledMs =
        durationMs * (75U + static_cast<std::uint32_t>(velocity) * 50U /
                                 127U) /
        100U;
    const std::uint32_t durationSamples =
        velocityScaledMs * kSampleRateHz / 1000U;
    state.envelopeStep = static_cast<std::int32_t>(
        (32767U + durationSamples - 1U) /
        (durationSamples == 0 ? 1U : durationSamples));

    const std::int32_t adjustedPitch = clampMidiValue(
        static_cast<std::int32_t>(parameters.pitch) + pitchVariation);
    state.pitchEnvelope = 32767;
    state.pitchControl = adjustedPitch;
    if (voice == VoiceId::Clap) {
        state.clapSpacing = static_cast<std::uint16_t>(
            144U + static_cast<std::uint16_t>(parameters.spread) * 4U);
    }

    if (voice == VoiceId::ClosedHat) {
        triggerChoke(VoiceId::OpenHat);
        triggerChoke(VoiceId::Cymbal);
    }

    if (voice == VoiceId::Kick) {
        state.phaseA = static_cast<std::uint32_t>(adjustedPitch) << 16;
    } else if (voice == VoiceId::Snare) {
        state.phaseA = static_cast<std::uint32_t>(adjustedPitch) << 16;
        state.phaseB = state.phaseA ^ 0x40000000U;
    }
}

void MinimalDrumEngine::triggerChoke(VoiceId voice) {
    VoiceState& state = states_[static_cast<std::uint8_t>(voice)];
    if (state.envelope > 0) {
        state.envelopeStep = (state.envelope + kChokeSamples - 1) /
                             kChokeSamples;
    }
}

void MinimalDrumEngine::updateEnvelope(VoiceState& state) {
    if (state.envelope > 0) {
        state.envelope -= state.envelopeStep;
        if (state.envelope < 0) {
            state.envelope = 0;
        }
    }
    if (state.pitchEnvelope > 0) {
        state.pitchEnvelope -= (state.pitchEnvelope >> 8) + 1;
    }
    ++state.samplesSinceTrigger;
}

void MinimalDrumEngine::onMidiMessage(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) {
    const std::uint8_t message = status & 0xF0U;
    const std::uint8_t note = data1 & 0x7FU;
    const std::uint8_t value = data2 & 0x7FU;

    if (message == 0x90U && value != 0) {
        switch (note) {
        case 36:
            triggerVoice(VoiceId::Kick, value);
            break;
        case 38:
            triggerVoice(VoiceId::Snare, value);
            break;
        case 39:
            triggerVoice(VoiceId::Clap, value);
            break;
        case 42:
            triggerVoice(VoiceId::ClosedHat, value);
            break;
        case 46:
            triggerVoice(VoiceId::OpenHat, value);
            break;
        case 49:
            setCymbalMode(CymbalMode::Crash);
            triggerVoice(VoiceId::Cymbal, value);
            break;
        case 51:
            setCymbalMode(CymbalMode::Ride);
            triggerVoice(VoiceId::Cymbal, value);
            break;
        default:
            break;
        }
    } else if (message == 0xB0U) {
        switch (note) {
        case 20:
            setVoiceParam(VoiceId::Kick, DrumParam::Decay, value);
            break;
        case 21:
            setVoiceParam(VoiceId::Kick, DrumParam::Pitch, value);
            break;
        case 22:
            setVoiceParam(VoiceId::Snare, DrumParam::Decay, value);
            break;
        case 23:
            setVoiceParam(VoiceId::Clap, DrumParam::Decay, value);
            break;
        case 24:
            setVoiceParam(VoiceId::ClosedHat, DrumParam::Decay, value);
            break;
        case 25:
            setVoiceParam(VoiceId::OpenHat, DrumParam::Decay, value);
            break;
        case 26:
            setVoiceParam(VoiceId::Cymbal, DrumParam::Decay, value);
            break;
        case 27:
            setDrift(static_cast<std::uint8_t>(
                static_cast<std::uint16_t>(value) * 100U / 127U));
            break;
        case 28: {
            const std::uint8_t typeIndex = value < 127
                ? static_cast<std::uint8_t>(
                      static_cast<std::uint16_t>(value) * 5U / 128U)
                : 4;
            selectedNoiseType_ =
                static_cast<openmodular::NoiseType>(typeIndex);
            for (std::uint8_t i = 0; i < kVoiceCount; ++i) {
                noiseEngines_[i].setType(selectedNoiseType_);
            }
            break;
        }
        default:
            break;
        }
    }
}

std::int16_t MinimalDrumEngine::renderVoice(VoiceId voice) {
    const std::uint8_t index = static_cast<std::uint8_t>(voice);
    VoiceState& state = states_[index];
    const VoiceParameters& parameters = parameters_[index];
    if (state.envelope == 0) {
        return 0;
    }

    const std::int32_t velocityBrightness =
        static_cast<std::int32_t>(parameters.tone) +
        (state.velocityGain >> 9);
    const std::uint16_t filterCoefficient =
        static_cast<std::uint16_t>(
            kFilterCoefficientMinQ15 +
            static_cast<std::uint32_t>(
                velocityBrightness > 127 ? 127 : velocityBrightness) *
                kFilterCoefficientRangeQ15 / 127U);
    std::int32_t sample = 0;

    switch (voice) {
    case VoiceId::Kick: {
        const std::int32_t pitch =
            static_cast<std::int32_t>(state.pitchControl);
        const std::uint32_t baseFrequency =
            35U + static_cast<std::uint32_t>(pitch) * 60U / 127U;
        const std::uint32_t startFrequency =
            baseFrequency + 90U +
            static_cast<std::uint32_t>(parameters.punch) * 2U;
        const std::uint32_t sweep =
            static_cast<std::uint32_t>(
                (startFrequency - baseFrequency) *
                static_cast<std::uint32_t>(state.pitchEnvelope)) /
            32767U;
        const std::uint32_t frequency = baseFrequency + sweep;
        state.phaseA += frequencyIncrement(frequency);
        sample = sineSample(state.phaseA);
        if (state.samplesSinceTrigger == 0) {
            sample += static_cast<std::int32_t>(parameters.punch) * 180;
        }
        if (sample > 32767) {
            sample = 32767;
        }
        break;
    }
    case VoiceId::Snare: {
        const std::uint32_t frequency =
            130U + static_cast<std::uint32_t>(state.pitchControl) * 2U;
        state.phaseA += frequencyIncrement(frequency);
        state.phaseB += frequencyIncrement(frequency * 3U / 2U);
        const std::int32_t body =
            (static_cast<std::int32_t>(sineSample(state.phaseA)) +
             sineSample(state.phaseB)) /
            2;
        const std::int32_t noise = noiseEngines_[index].process();
        state.lowpassA = lowpass(state.lowpassA, noise, filterCoefficient);
        const std::int32_t snareNoise =
            multiplyQ15(state.lowpassA, parameters.snappy * 258);
        sample = body / 2 + snareNoise;
        break;
    }
    case VoiceId::Clap: {
        const std::uint32_t spacing = state.clapSpacing;
        const std::uint32_t elapsed = state.samplesSinceTrigger;
        bool burstActive = false;
        for (std::uint8_t burst = 0; burst < 4; ++burst) {
            const std::uint32_t start =
                static_cast<std::uint32_t>(burst) * spacing;
            if (elapsed >= start && elapsed < start + 110U) {
                burstActive = true;
                break;
            }
        }
        const std::int32_t input =
            burstActive ? noiseEngines_[index].process() : 0;
        state.lowpassA = lowpass(
            state.lowpassA, input,
            static_cast<std::uint16_t>(filterCoefficient / 3U));
        state.lowpassB = lowpass(
            state.lowpassB, input, filterCoefficient);
        sample = state.lowpassB - state.lowpassA;
        break;
    }
    case VoiceId::ClosedHat:
    case VoiceId::OpenHat: {
        const std::int32_t input = noiseEngines_[index].process();
        state.lowpassA = lowpass(state.lowpassA, input, filterCoefficient);
        const std::int32_t highpass = input - state.lowpassA;
        if (voice == VoiceId::ClosedHat) {
            sample = highpass + multiplyQ15(
                state.previousHighpass, 6144);
        } else {
            sample = highpass;
        }
        state.previousHighpass = highpass;
        break;
    }
    case VoiceId::Cymbal: {
        const std::int32_t input = noiseEngines_[index].process();
        state.lowpassA = lowpass(
            state.lowpassA, input,
            static_cast<std::uint16_t>(filterCoefficient / 2U));
        state.lowpassB = lowpass(
            state.lowpassB, input,
            static_cast<std::uint16_t>(filterCoefficient));
        const std::int32_t bandpass = state.lowpassB - state.lowpassA;
        const std::int32_t highpass = input - state.lowpassB;
        const std::int32_t mix =
            static_cast<std::int32_t>(parameters.metallicMix) * 258;
        sample = cymbalMode_ == CymbalMode::Ride
            ? multiplyQ15(bandpass, 32767 - mix) +
                  multiplyQ15(highpass, mix)
            : multiplyQ15(bandpass, mix) +
                  multiplyQ15(highpass, 32767 - mix);
        break;
    }
    case VoiceId::Count:
        return 0;
    }

    sample = scaleByEnvelope(sample, state.envelope);
    sample = scaleByEnvelope(sample, state.velocityGain);
    updateEnvelope(state);
    return static_cast<std::int16_t>(
        sample < -32768 ? -32768 : sample > 32767 ? 32767 : sample);
}

std::int16_t MinimalDrumEngine::renderSample() {
    std::int32_t mix = 0;
    for (std::uint8_t i = 0; i < kVoiceCount; ++i) {
        mix += renderVoice(static_cast<VoiceId>(i));
    }
    mix /= 3;

    const std::int32_t magnitude = mix < 0 ? -mix : mix;
    const std::int32_t clipped =
        (mix * 32767) / (32767 + magnitude);
    return static_cast<std::int16_t>(clipped);
}

void MinimalDrumEngine::renderBlock(
    std::int16_t* outBuffer,
    std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        outBuffer[i] = renderSample();
    }
}

} // namespace openmodular
