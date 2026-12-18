#include "minimal_drum_engine.h"

namespace openmodular {

namespace {

constexpr std::uint32_t kEnvelopeMaximumQ16 = 65535;
constexpr std::uint32_t kEnvelopeAttackStepQ16 = 1365;
// La etapa de decaimiento usa una envolvente de 32 bits (Q32): con Q16 el
// truncamiento de (env * coef) >> 16 resta al menos 1 LSB por muestra y la
// cola pasa a ser lineal y mas corta que la pedida.
constexpr std::uint32_t kEnvelopeMaximumQ32 = 0xFFFFFFFFU;
// Por debajo de esto (~ -80 dB) la voz se da por terminada.
constexpr std::uint32_t kEnvelopeSilenceQ16 = 6;
constexpr std::uint32_t kQ16One = 65536;
constexpr std::uint16_t kFilterCoefficientMinQ15 = 512;
constexpr std::uint16_t kFilterCoefficientRangeQ15 = 23000;
constexpr std::uint32_t kChokeSamples = 240;
constexpr std::uint32_t kSnareTonalDecayMs = 180;
constexpr std::uint32_t kSnareSecondTonalDecayMs = 90;
constexpr std::uint32_t kClapBurstDecayMs = 8;
constexpr std::int32_t kKickPeak = 14500;
constexpr std::int32_t kSnarePeak = 11000;
constexpr std::int32_t kClapPeak = 20000;
constexpr std::int32_t kClapBurstGainQ15 = 131072;
constexpr std::int32_t kClapTailGainQ15 = 16384;
constexpr std::int32_t kClapMakeupGainQ15 = 65536;
constexpr std::int32_t kSnareNoiseGainQ15 = 65536;
constexpr std::int32_t kSnareSecondModeGainQ15 = 13107;
constexpr std::int32_t kHatCymbalPeak = 8000;
constexpr std::int32_t kCymbalPeak = 10000;
constexpr std::int32_t kCymbalNoiseGainQ15 = 40960;
constexpr std::int32_t kSoftClipThreshold = 28000;
constexpr std::int32_t kSoftClipRange = 4767;
constexpr std::int32_t kQ15One = 32768;
constexpr std::int32_t kSvfDampingButterworthQ15 = 46341;
constexpr std::int32_t kSvfDampingMetallicQ15 = 13107;
constexpr std::int32_t kSvfDampingCymbalQ15 = 10240;
constexpr std::int16_t kSineTable[256] = {
    0, 804, 1608, 2410, 3212, 4011, 4808, 5602, 6393, 7179, 7962, 8739, 9512, 10278, 11039, 11793,
    12539, 13279, 14010, 14732, 15446, 16151, 16846, 17530, 18204, 18868, 19519, 20159, 20787, 21403, 22005, 22594,
    23170, 23731, 24279, 24811, 25329, 25832, 26319, 26790, 27245, 27683, 28105, 28510, 28898, 29268, 29621, 29956,
    30273, 30571, 30852, 31113, 31356, 31580, 31785, 31971, 32137, 32285, 32412, 32521, 32609, 32678, 32728, 32757,
    32767, 32757, 32728, 32678, 32609, 32521, 32412, 32285, 32137, 31971, 31785, 31580, 31356, 31113, 30852, 30571,
    30273, 29956, 29621, 29268, 28898, 28510, 28105, 27683, 27245, 26790, 26319, 25832, 25329, 24811, 24279, 23731,
    23170, 22594, 22005, 21403, 20787, 20159, 19519, 18868, 18204, 17530, 16846, 16151, 15446, 14732, 14010, 13279,
    12539, 11793, 11039, 10278, 9512, 8739, 7962, 7179, 6393, 5602, 4808, 4011, 3212, 2410, 1608, 804,
    0, -804, -1608, -2410, -3212, -4011, -4808, -5602, -6393, -7179, -7962, -8739, -9512, -10278, -11039, -11793,
    -12539, -13279, -14010, -14732, -15446, -16151, -16846, -17530, -18204, -18868, -19519, -20159, -20787, -21403, -22005, -22594,
    -23170, -23731, -24279, -24811, -25329, -25832, -26319, -26790, -27245, -27683, -28105, -28510, -28898, -29268, -29621, -29956,
    -30273, -30571, -30852, -31113, -31356, -31580, -31785, -31971, -32137, -32285, -32412, -32521, -32609, -32678, -32728, -32757,
    -32767, -32757, -32728, -32678, -32609, -32521, -32412, -32285, -32137, -31971, -31785, -31580, -31356, -31113, -30852, -30571,
    -30273, -29956, -29621, -29268, -28898, -28510, -28105, -27683, -27245, -26790, -26319, -25832, -25329, -24811, -24279, -23731,
    -23170, -22594, -22005, -21403, -20787, -20159, -19519, -18868, -18204, -17530, -16846, -16151, -15446, -14732, -14010, -13279,
    -12539, -11793, -11039, -10278, -9512, -8739, -7962, -7179, -6393, -5602, -4808, -4011, -3212, -2410, -1608, -804
};

std::int32_t multiplyQ15(std::int32_t value, std::int32_t gainQ15) {
    return static_cast<std::int32_t>(
        (static_cast<std::int64_t>(value) * gainQ15) >> 15);
}

std::int32_t scaleByEnvelope(std::int32_t sample, std::uint32_t envelopeQ16) {
    return static_cast<std::int32_t>(
        (static_cast<std::int64_t>(sample) * envelopeQ16) >> 16);
}

std::uint16_t coefficientForHz(std::uint32_t frequencyHz) {
    const std::uint32_t coefficient = frequencyHz * 137U / 32U;
    return static_cast<std::uint16_t>(
        coefficient > 30000U ? 30000U : coefficient);
}

std::int32_t voicePeak(VoiceId voice) {
    switch (voice) {
    case VoiceId::Kick:
        return kKickPeak;
    case VoiceId::Snare:
        return kSnarePeak;
    case VoiceId::Clap:
        return kClapPeak;
    case VoiceId::ClosedHat:
    case VoiceId::OpenHat:
        return kHatCymbalPeak;
    case VoiceId::Cymbal:
        return kCymbalPeak;
    case VoiceId::Count:
        return 0;
    }
    return 0;
}

std::int32_t softClip(std::int32_t sample) {
    const std::int32_t magnitude = sample < 0 ? -sample : sample;
    if (magnitude <= kSoftClipThreshold) {
        return sample;
    }

    const std::int32_t excess = magnitude - kSoftClipThreshold;
    const std::int32_t clippedMagnitude =
        kSoftClipThreshold +
        (excess * kSoftClipRange) / (excess + kSoftClipRange);
    return sample < 0 ? -clippedMagnitude : clippedMagnitude;
}

std::int32_t saturateToInt32(std::int64_t value) {
    if (value > INT32_MAX) {
        return INT32_MAX;
    }
    return value < INT32_MIN ? INT32_MIN : static_cast<std::int32_t>(value);
}

std::uint32_t mapLinear(
    std::uint8_t value,
    std::uint32_t minimum,
    std::uint32_t range) {
    return minimum + static_cast<std::uint32_t>(value) * range / 127U;
}

} // namespace

MinimalDrumEngine::MinimalDrumEngine() {
    parameters_[static_cast<std::uint8_t>(VoiceId::Kick)].freq = 32;
    parameters_[static_cast<std::uint8_t>(VoiceId::Snare)].freq = 32;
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
        noiseEngines_[i].setMetallicPitch(parameters_[i].freq);
    }
    for (std::uint8_t i = 0; i < kVoiceCount; ++i) {
        updateFilterCoefficients(static_cast<VoiceId>(i));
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
    constexpr std::uint32_t kTableIndexShift = 24;
    constexpr std::uint32_t kTableFractionMask = 0x00FFFFFFU;
    const std::uint32_t index = phase >> kTableIndexShift;
    const std::uint32_t fraction = phase & kTableFractionMask;
    const std::int32_t first = kSineTable[index];
    const std::int32_t second = kSineTable[(index + 1U) & 0xFFU];
    const std::int64_t interpolated =
        (static_cast<std::int64_t>(second - first) * fraction) >> 24;
    return static_cast<std::int16_t>(first + interpolated);
}

std::int32_t MinimalDrumEngine::lowpass(
    std::int32_t previous,
    std::int32_t input,
    std::uint16_t coefficientQ15) {
    const std::int64_t difference =
        static_cast<std::int64_t>(input) - previous;
    return previous + static_cast<std::int32_t>(
        (difference * coefficientQ15) >> 15);
}

MinimalDrumEngine::SvfCoefficients MinimalDrumEngine::makeSvfCoefficients(
    std::uint32_t frequencyHz,
    std::int32_t dampingQ15) {
    // Approximate the bilinear pre-warping term; cache the result per control.
    const std::uint32_t gQ15 = frequencyHz * 4U * kQ15One / kSampleRateHz;
    const std::int64_t denominatorQ15 =
        kQ15One +
        (static_cast<std::int64_t>(gQ15) * (gQ15 + dampingQ15) >> 15);
    const std::int32_t a1 = static_cast<std::int32_t>(
        static_cast<std::int64_t>(kQ15One) * kQ15One / denominatorQ15);
    const std::int32_t a2 = static_cast<std::int32_t>(
        static_cast<std::int64_t>(gQ15) * a1 >> 15);
    const std::int32_t a3 = static_cast<std::int32_t>(
        static_cast<std::int64_t>(gQ15) * a2 >> 15);
    return {a1, a2, a3, dampingQ15};
}

MinimalDrumEngine::SvfOutput MinimalDrumEngine::processSvf(
    SvfState& state,
    const SvfCoefficients& coefficients,
    std::int32_t input) {
    const std::int32_t v3 = saturateToInt32(
        static_cast<std::int64_t>(input) - state.integrator2);
    const std::int32_t v1 = saturateToInt32(
        (static_cast<std::int64_t>(coefficients.a1) * state.integrator1 +
         static_cast<std::int64_t>(coefficients.a2) * v3) >> 15);
    const std::int32_t v2 = saturateToInt32(
        static_cast<std::int64_t>(state.integrator2) +
        ((static_cast<std::int64_t>(coefficients.a2) * state.integrator1) >>
         15) +
        ((static_cast<std::int64_t>(coefficients.a3) * v3) >> 15));

    state.integrator1 = saturateToInt32(
        static_cast<std::int64_t>(2) * v1 - state.integrator1);
    state.integrator2 = saturateToInt32(
        static_cast<std::int64_t>(2) * v2 - state.integrator2);
    const std::int32_t highpass = saturateToInt32(
        static_cast<std::int64_t>(input) -
        ((static_cast<std::int64_t>(coefficients.dampingQ15) * v1) >> 15) -
        v2);
    return {v2, v1, highpass};
}

std::uint32_t MinimalDrumEngine::frequencyIncrement(
    std::uint32_t frequencyQ8) {
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(frequencyQ8) << 24) / kSampleRateHz);
}

std::uint32_t MinimalDrumEngine::decayCoefficientQ16(
    std::uint32_t durationMs) {
    const std::uint32_t samples =
        durationMs * kSampleRateHz / 1000U;
    if (samples == 0) {
        return 1;
    }
    const std::uint32_t decrement = 301465U / samples;
    return decrement >= kQ16One ? 1 : kQ16One - decrement;
}

std::uint32_t MinimalDrumEngine::decayCoefficientQ32(
    std::uint32_t durationMs) {
    const std::uint32_t samples =
        durationMs * kSampleRateHz / 1000U;
    if (samples == 0) {
        return 1;
    }
    // Mismo decremento que decayCoefficientQ16 (-40 dB en durationMs),
    // pero con 32 bits de resolucion.
    const std::uint64_t decrement =
        (static_cast<std::uint64_t>(301465U) << 16) / samples;
    return decrement >= 0xFFFFFFFFULL
        ? 1U
        : static_cast<std::uint32_t>(0xFFFFFFFFULL - decrement);
}

std::uint32_t MinimalDrumEngine::decayDurationMs(
    VoiceId voice,
    std::uint8_t decay,
    CymbalMode cymbalMode) {
    switch (voice) {
    case VoiceId::Kick:
        return 80U + static_cast<std::uint32_t>(decay) * 12U;
    case VoiceId::Snare:
        return 60U + static_cast<std::uint32_t>(decay) * 8U;
    case VoiceId::Clap:
        return 80U + static_cast<std::uint32_t>(decay) * 12U;
    case VoiceId::ClosedHat:
        return 10U + static_cast<std::uint32_t>(decay) * 2U;
    case VoiceId::OpenHat:
        return 100U + static_cast<std::uint32_t>(decay) * 20U;
    case VoiceId::Cymbal:
        return cymbalMode == CymbalMode::Crash
            ? 300U + static_cast<std::uint32_t>(decay) * 22U
            : 150U + static_cast<std::uint32_t>(decay) * 12U;
    case VoiceId::Count:
        break;
    }
    return 1;
}

std::uint32_t MinimalDrumEngine::multiplyEnvelopeQ16(
    std::uint32_t envelope,
    std::uint32_t coefficientQ16) {
    return static_cast<std::uint32_t>(
        (static_cast<std::uint64_t>(envelope) * coefficientQ16) >> 16);
}

void MinimalDrumEngine::setVoiceParam(
    VoiceId voice,
    DrumParam param,
    std::uint8_t value) {
    if (!isValidVoice(voice)) {
        return;
    }
    value = clampMidiValue(value);

    const std::uint8_t index = static_cast<std::uint8_t>(voice);
    VoiceParameters& parameters = parameters_[index];
    switch (param) {
    case DrumParam::Freq:
        parameters.freq = value;
        if (voice == VoiceId::ClosedHat || voice == VoiceId::OpenHat ||
            voice == VoiceId::Cymbal) {
            noiseEngines_[index].setMetallicPitch(value);
        }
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
        noiseEngines_[index].setType(
            static_cast<openmodular::NoiseType>(typeIndex));
        break;
    }
    }
    updateFilterCoefficients(voice);
}

void MinimalDrumEngine::updateFilterCoefficients(VoiceId voice) {
    VoiceParameters& parameters =
        parameters_[static_cast<std::uint8_t>(voice)];
    switch (voice) {
    case VoiceId::Kick:
        parameters.filterA = makeSvfCoefficients(
            mapLinear(parameters.tone, 350U, 7200U),
            kSvfDampingButterworthQ15);
        break;
    case VoiceId::ClosedHat:
    case VoiceId::OpenHat:
    case VoiceId::Cymbal:
        parameters.filterA = makeSvfCoefficients(
            mapLinear(parameters.freq, 1200U, 8200U),
            voice == VoiceId::Cymbal
                ? kSvfDampingCymbalQ15
                : kSvfDampingMetallicQ15);
        parameters.filterB = makeSvfCoefficients(
            mapLinear(parameters.tone, 1800U, 8500U),
            kSvfDampingButterworthQ15);
        break;
    case VoiceId::Snare:
    case VoiceId::Clap:
    case VoiceId::Count:
        break;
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
    const std::uint32_t envelope = state.active ? state.envelope : 0;
    const std::uint32_t envelopeFine = state.active ? state.envelopeFine : 0;
    state = VoiceState{};
    state.envelope = envelope;
    state.envelopeFine = envelopeFine;
    state.attacking = true;
    state.active = true;
    state.velocityGain =
        static_cast<std::int32_t>(velocity) * 32767 / 127;

    const std::int32_t random = nextRandom();
    const std::int32_t pitchVariation =
        random * drift_ / 100 / 4096;
    const std::int32_t decayVariation =
        random * drift_ / 100 / 2048;
    const std::uint8_t adjustedDecay = clampMidiValue(
        static_cast<std::int32_t>(parameters.decay) + decayVariation);
    const std::uint32_t durationMs =
        decayDurationMs(voice, adjustedDecay, cymbalMode_);
    const std::uint32_t velocityScaledMs =
        durationMs * (75U + static_cast<std::uint32_t>(velocity) * 50U /
                                 127U) /
        100U;
    state.decayCoefficientQ32 = decayCoefficientQ32(velocityScaledMs);

    const std::int32_t adjustedFreq = clampMidiValue(
        static_cast<std::int32_t>(parameters.freq) + pitchVariation);
    state.pitchControl = static_cast<std::uint8_t>(adjustedFreq);
    if (voice == VoiceId::ClosedHat || voice == VoiceId::OpenHat ||
        voice == VoiceId::Cymbal) {
        noiseEngines_[index].setMetallicPitch(state.pitchControl);
    }
    state.pitchEnvelope = kEnvelopeMaximumQ16;
    const std::uint32_t pitchDecayMs = voice == VoiceId::Kick
        ? 8U - static_cast<std::uint32_t>(parameters.punch) * 3U / 127U
        : 55U - static_cast<std::uint32_t>(parameters.punch) * 40U / 127U;
    state.pitchDecayCoefficientQ16 = decayCoefficientQ16(pitchDecayMs);

    if (voice == VoiceId::Snare) {
        state.tonalEnvelope = kEnvelopeMaximumQ16;
        state.tonalDecayCoefficientQ16 =
            decayCoefficientQ16(kSnareTonalDecayMs);
        state.tonalSecondEnvelope = kEnvelopeMaximumQ16;
        state.tonalSecondDecayCoefficientQ16 =
            decayCoefficientQ16(kSnareSecondTonalDecayMs);
    }
    if (voice == VoiceId::Cymbal) {
        state.transientEnvelope = kEnvelopeMaximumQ16;
        state.transientDecayCoefficientQ16 = decayCoefficientQ16(18U);
    }
    if (voice == VoiceId::Clap) {
        state.clapSpacing = mapLinear(parameters.spread, 480U, 96U);
        state.clapDecayCoefficientQ16 =
            decayCoefficientQ16(kClapBurstDecayMs);
        state.clapEnvelopes[0] = kEnvelopeMaximumQ16;
    }

    if (voice == VoiceId::ClosedHat) {
        triggerChoke(VoiceId::OpenHat);
        triggerChoke(VoiceId::Cymbal);
    }

    if (voice == VoiceId::Kick || voice == VoiceId::Snare) {
        state.phaseA = static_cast<std::uint32_t>(adjustedFreq) << 16;
        if (voice == VoiceId::Snare) {
            state.phaseB = state.phaseA ^ 0x40000000U;
        }
    }
}

void MinimalDrumEngine::triggerChoke(VoiceId voice) {
    VoiceState& state = states_[static_cast<std::uint8_t>(voice)];
    if (state.active) {
        // El choke pasa a decaimiento desde el nivel actual, aunque la voz
        // siga en el ataque.
        state.envelopeFine = state.envelope << 16;
        state.attacking = false;
        state.decayCoefficientQ32 = decayCoefficientQ32(
            kChokeSamples * 1000U / kSampleRateHz);
        state.transientEnvelope = 0;
    }
}

void MinimalDrumEngine::updateEnvelope(VoiceState& state) {
    if (state.attacking) {
        const std::uint32_t next =
            state.envelope + kEnvelopeAttackStepQ16;
        if (next >= kEnvelopeMaximumQ16) {
            state.envelope = kEnvelopeMaximumQ16;
            state.envelopeFine = kEnvelopeMaximumQ32;
            state.attacking = false;
        } else {
            state.envelope = next;
        }
    } else {
        state.envelopeFine = static_cast<std::uint32_t>(
            (static_cast<std::uint64_t>(state.envelopeFine) *
             state.decayCoefficientQ32) >> 32);
        state.envelope = state.envelopeFine >> 16;
        if (state.envelope < kEnvelopeSilenceQ16) {
            state.envelope = 0;
            state.envelopeFine = 0;
            state.active = false;
        }
    }
    if (state.pitchEnvelope != 0) {
        state.pitchEnvelope = multiplyEnvelopeQ16(
            state.pitchEnvelope, state.pitchDecayCoefficientQ16);
    }
    if (state.tonalEnvelope != 0) {
        state.tonalEnvelope = multiplyEnvelopeQ16(
            state.tonalEnvelope, state.tonalDecayCoefficientQ16);
    }
    if (state.tonalSecondEnvelope != 0) {
        state.tonalSecondEnvelope = multiplyEnvelopeQ16(
            state.tonalSecondEnvelope,
            state.tonalSecondDecayCoefficientQ16);
    }
    if (state.transientEnvelope != 0) {
        state.transientEnvelope = multiplyEnvelopeQ16(
            state.transientEnvelope, state.transientDecayCoefficientQ16);
    }
    for (std::uint8_t i = 0; i < 3; ++i) {
        if (state.clapEnvelopes[i] != 0) {
            state.clapEnvelopes[i] = multiplyEnvelopeQ16(
                state.clapEnvelopes[i], state.clapDecayCoefficientQ16);
        }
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
            setVoiceParam(VoiceId::Kick, DrumParam::Freq, value);
            break;
        case 22:
            setVoiceParam(VoiceId::Kick, DrumParam::Punch, value);
            break;
        case 23:
            setVoiceParam(VoiceId::Kick, DrumParam::Tone, value);
            break;
        case 24:
            setVoiceParam(VoiceId::Snare, DrumParam::Decay, value);
            break;
        case 25:
            setVoiceParam(VoiceId::Snare, DrumParam::Snappy, value);
            break;
        case 26:
            setVoiceParam(VoiceId::Snare, DrumParam::Freq, value);
            break;
        case 27:
            setVoiceParam(VoiceId::Clap, DrumParam::Decay, value);
            break;
        case 28:
            setVoiceParam(VoiceId::Clap, DrumParam::Tone, value);
            break;
        case 29:
            setVoiceParam(VoiceId::ClosedHat, DrumParam::Decay, value);
            break;
        case 30:
            setVoiceParam(VoiceId::OpenHat, DrumParam::Decay, value);
            break;
        case 31:
            setVoiceParam(VoiceId::Cymbal, DrumParam::Decay, value);
            break;
        case 32:
            setVoiceParam(VoiceId::ClosedHat, DrumParam::Tone, value);
            setVoiceParam(VoiceId::OpenHat, DrumParam::Tone, value);
            setVoiceParam(VoiceId::Cymbal, DrumParam::Tone, value);
            break;
        case 33:
            setDrift(static_cast<std::uint8_t>(
                static_cast<std::uint16_t>(value) * 100U / 127U));
            break;
        case 34: {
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
        case 35:
            setVoiceParam(VoiceId::Snare, DrumParam::Tone, value);
            break;
        case 36:
            setVoiceParam(VoiceId::Clap, DrumParam::Freq, value);
            break;
        case 37:
            setVoiceParam(VoiceId::ClosedHat, DrumParam::Freq, value);
            setVoiceParam(VoiceId::OpenHat, DrumParam::Freq, value);
            break;
        case 38:
            setVoiceParam(VoiceId::Cymbal, DrumParam::Freq, value);
            break;
        case 39:
            setVoiceParam(VoiceId::Cymbal, DrumParam::MetallicMix, value);
            break;
        default:
            break;
        }
    }
}

std::int16_t MinimalDrumEngine::renderVoice(VoiceId voice) {
    const std::uint8_t index = static_cast<std::uint8_t>(voice);
    VoiceState& state = states_[index];
    const VoiceParameters& parameters = parameters_[index];
    if (!state.active) {
        return 0;
    }

    const std::uint32_t brightness =
        static_cast<std::uint32_t>(parameters.tone) +
        static_cast<std::uint32_t>(state.velocityGain >> 9);
    const std::uint32_t clampedBrightness =
        brightness > 127U ? 127U : brightness;
    std::uint16_t filterCoefficient = static_cast<std::uint16_t>(
        kFilterCoefficientMinQ15 +
        clampedBrightness * kFilterCoefficientRangeQ15 / 127U);
    switch (voice) {
    case VoiceId::Clap:
        filterCoefficient = coefficientForHz(
            mapLinear(parameters.freq, 1100U, 250U));
        break;
    default:
        break;
    }
    std::int32_t sample = 0;

    switch (voice) {
    case VoiceId::Kick: {
        const std::uint32_t baseFrequencyQ8 =
            mapLinear(state.pitchControl, 36U * 256U, 59U * 256U);
        const std::uint32_t pitchDepthQ8 =
            (20U + static_cast<std::uint32_t>(parameters.punch) * 2U) * 256U;
        const std::uint32_t sweepQ8 = static_cast<std::uint32_t>(
            static_cast<std::uint64_t>(pitchDepthQ8) *
            state.pitchEnvelope >> 16);
        const std::uint32_t frequencyQ8 = baseFrequencyQ8 + sweepQ8;
        state.phaseA += frequencyIncrement(frequencyQ8);
        const std::int32_t fundamental = sineSample(state.phaseA);
        const std::int32_t harmonic = sineSample(state.phaseA * 2U);
        sample = fundamental + multiplyQ15(
            harmonic, static_cast<std::int32_t>(parameters.tone) * 128);
        if (state.samplesSinceTrigger < 48U) {
            sample += static_cast<std::int32_t>(parameters.punch) *
                      static_cast<std::int32_t>(48U -
                                                state.samplesSinceTrigger) *
                      12;
        }
        sample = softClip(sample);
        sample = processSvf(
            state.filterA, parameters.filterA, sample).lowpass;
        break;
    }
    case VoiceId::Snare: {
        const std::uint32_t frequencyQ8 =
            mapLinear(state.pitchControl, 150U * 256U, 60U * 256U);
        state.phaseA += frequencyIncrement(frequencyQ8);
        state.phaseB += frequencyIncrement(frequencyQ8 * 183U / 100U);
        const std::int32_t fundamental = scaleByEnvelope(
            sineSample(state.phaseA), state.tonalEnvelope);
        const std::int32_t secondMode = multiplyQ15(
            scaleByEnvelope(
                sineSample(state.phaseB), state.tonalSecondEnvelope),
            kSnareSecondModeGainQ15);
        const std::int32_t body = (fundamental + secondMode) / 4;
        const std::uint32_t tonalMixQ15 =
            (84U + static_cast<std::uint32_t>(127U - parameters.snappy) *
                       43U / 127U) *
            258U;
        const std::int32_t tonalBody =
            multiplyQ15(body, static_cast<std::int32_t>(tonalMixQ15));
        const std::int32_t noise = noiseEngines_[index].process();
        const std::uint32_t lowCutHz =
            mapLinear(parameters.tone, 450U, 1050U);
        const std::uint32_t highCutHz =
            mapLinear(parameters.tone, 3000U, 1500U);
        state.lowpassA = lowpass(
            state.lowpassA, noise, coefficientForHz(lowCutHz));
        state.lowpassB = lowpass(
            state.lowpassB, noise, coefficientForHz(highCutHz));
        const std::int32_t bandpass = state.lowpassB - state.lowpassA;
        const std::int32_t snareNoise = multiplyQ15(
            multiplyQ15(bandpass, kSnareNoiseGainQ15),
            static_cast<std::int32_t>(parameters.snappy) * 258);
        sample = tonalBody + snareNoise;
        break;
    }
    case VoiceId::Clap: {
        const std::uint32_t elapsed = state.samplesSinceTrigger;
        for (std::uint8_t burst = 1; burst < 3; ++burst) {
            if (elapsed == static_cast<std::uint32_t>(burst) *
                                state.clapSpacing) {
                state.clapEnvelopes[burst] = kEnvelopeMaximumQ16;
            }
        }
        std::int32_t burstMix = 0;
        for (std::uint8_t burst = 0; burst < 3; ++burst) {
            if (state.clapEnvelopes[burst] != 0) {
                burstMix += scaleByEnvelope(
                    noiseEngines_[index].process(),
                    state.clapEnvelopes[burst]);
            }
        }
        const std::int32_t tail =
            elapsed >= state.clapSpacing * 3U
                ? multiplyQ15(
                      noiseEngines_[index].process(), kClapTailGainQ15)
                : 0;
        const std::int32_t input =
            multiplyQ15(burstMix, kClapBurstGainQ15) + tail;
        const std::uint32_t bandwidthPercent =
            35U + static_cast<std::uint32_t>(parameters.tone) * 30U / 127U;
        const std::uint32_t bandwidthScale = 100U + bandwidthPercent;
        const std::uint16_t lowCoefficient = static_cast<std::uint16_t>(
            filterCoefficient * 100U / bandwidthScale > 512U
                ? filterCoefficient * 100U / bandwidthScale
                : 512U);
        const std::uint16_t highCoefficient = static_cast<std::uint16_t>(
            filterCoefficient * bandwidthScale / 100U > 30000U
                ? 30000U
                : filterCoefficient * bandwidthScale / 100U);
        state.lowpassA = lowpass(state.lowpassA, input, lowCoefficient);
        state.lowpassB = lowpass(state.lowpassB, input, highCoefficient);
        sample = state.lowpassB - state.lowpassA;
        break;
    }
    case VoiceId::ClosedHat:
    case VoiceId::OpenHat: {
        const std::int32_t noise =
            noiseEngines_[index].getType() == NoiseType::Metallic808
                ? noiseEngines_[index].processWhite()
                : noiseEngines_[index].process();
        const std::int32_t metallic = noiseEngines_[index].processMetallic();
        const std::int32_t input =
            (noise + metallic) / 2;
        const std::int32_t bandpass = processSvf(
            state.filterA, parameters.filterA, input).bandpass;
        sample = processSvf(
            state.filterB, parameters.filterB, bandpass).highpass;
        break;
    }
    case VoiceId::Cymbal: {
        const std::int32_t noise = noiseEngines_[index].processWhite();
        const std::int32_t metallic = noiseEngines_[index].processMetallic();
        const std::int32_t mixQ15 =
            static_cast<std::int32_t>(parameters.metallicMix) * 258;
        const std::int32_t input = multiplyQ15(
            metallic, mixQ15) +
            multiplyQ15(noise, 32767 - mixQ15);
        const std::int32_t gainedInput =
            multiplyQ15(input, kCymbalNoiseGainQ15);
        const std::int32_t bandpass = processSvf(
            state.filterA, parameters.filterA, gainedInput).bandpass;
        const std::int32_t filtered = processSvf(
            state.filterB, parameters.filterB, bandpass).highpass;
        const std::uint32_t cymbalGainQ16 =
            kEnvelopeMaximumQ16 / 2U + state.transientEnvelope / 2U;
        sample = scaleByEnvelope(filtered, state.envelope);
        sample = scaleByEnvelope(sample, cymbalGainQ16);
        break;
    }
    case VoiceId::Count:
        return 0;
    }

    if (voice != VoiceId::Cymbal) {
        sample = scaleByEnvelope(sample, state.envelope);
    }
    sample = scaleByEnvelope(sample, state.velocityGain);
    if (voice == VoiceId::Clap) {
        sample = multiplyQ15(sample, kClapMakeupGainQ15);
    }
    const std::int32_t peak = voicePeak(voice);
    sample = multiplyQ15(sample, peak);
    if (sample > peak) {
        sample = peak;
    } else if (sample < -peak) {
        sample = -peak;
    }
    updateEnvelope(state);
    return static_cast<std::int16_t>(
        sample < -32768 ? -32768 : sample > 32767 ? 32767 : sample);
}

std::int16_t MinimalDrumEngine::renderSample() {
    std::int32_t mix = 0;
    for (std::uint8_t i = 0; i < kVoiceCount; ++i) {
        mix += renderVoice(static_cast<VoiceId>(i));
    }
    return static_cast<std::int16_t>(softClip(mix));
}

void MinimalDrumEngine::renderBlock(
    std::int16_t* outBuffer,
    std::size_t size) {
    for (std::size_t i = 0; i < size; ++i) {
        outBuffer[i] = renderSample();
    }
}

} // namespace openmodular
