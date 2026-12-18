#include "minimal_drum_engine.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <fstream>
#include <iostream>
#include <vector>

namespace {

using openmodular::CymbalMode;
using openmodular::DrumParam;
using openmodular::MinimalDrumEngine;
using openmodular::VoiceId;

constexpr std::uint32_t kSampleRate = 48000;
constexpr std::uint32_t kTempoBpm = 126;
constexpr std::uint32_t kStepsPerBar = 16;
constexpr std::uint32_t kBarsPerPhrase = 4;
constexpr std::uint32_t kPhraseRepeats = 7;
constexpr std::uint32_t kPhraseSteps = kStepsPerBar * kBarsPerPhrase;
constexpr std::uint32_t kDurationSeconds = 60;

struct Event {
    std::uint8_t step;
    VoiceId voice;
    std::uint8_t velocity;
    CymbalMode cymbalMode;
};

constexpr std::array<Event, 69> kPattern{{
    {0, VoiceId::Kick, 116, CymbalMode::Crash},
    {0, VoiceId::ClosedHat, 92, CymbalMode::Crash},
    {0, VoiceId::Cymbal, 112, CymbalMode::Crash},
    {2, VoiceId::ClosedHat, 66, CymbalMode::Crash},
    {4, VoiceId::Kick, 92, CymbalMode::Crash},
    {4, VoiceId::Snare, 96, CymbalMode::Crash},
    {4, VoiceId::ClosedHat, 84, CymbalMode::Crash},
    {6, VoiceId::ClosedHat, 62, CymbalMode::Crash},
    {8, VoiceId::Kick, 104, CymbalMode::Crash},
    {8, VoiceId::ClosedHat, 94, CymbalMode::Crash},
    {10, VoiceId::Kick, 72, CymbalMode::Crash},
    {10, VoiceId::ClosedHat, 68, CymbalMode::Crash},
    {12, VoiceId::Kick, 96, CymbalMode::Crash},
    {12, VoiceId::Snare, 112, CymbalMode::Crash},
    {12, VoiceId::ClosedHat, 86, CymbalMode::Crash},
    {14, VoiceId::ClosedHat, 58, CymbalMode::Crash},
    {14, VoiceId::OpenHat, 98, CymbalMode::Crash},
    {16, VoiceId::Kick, 120, CymbalMode::Crash},
    {16, VoiceId::ClosedHat, 96, CymbalMode::Ride},
    {16, VoiceId::Cymbal, 92, CymbalMode::Ride},
    {18, VoiceId::ClosedHat, 64, CymbalMode::Ride},
    {20, VoiceId::Kick, 96, CymbalMode::Ride},
    {20, VoiceId::Clap, 104, CymbalMode::Ride},
    {20, VoiceId::ClosedHat, 82, CymbalMode::Ride},
    {22, VoiceId::ClosedHat, 60, CymbalMode::Ride},
    {22, VoiceId::OpenHat, 78, CymbalMode::Ride},
    {24, VoiceId::Kick, 100, CymbalMode::Ride},
    {24, VoiceId::ClosedHat, 92, CymbalMode::Ride},
    {26, VoiceId::ClosedHat, 70, CymbalMode::Ride},
    {28, VoiceId::Kick, 90, CymbalMode::Ride},
    {28, VoiceId::Clap, 88, CymbalMode::Ride},
    {28, VoiceId::ClosedHat, 84, CymbalMode::Ride},
    {30, VoiceId::ClosedHat, 62, CymbalMode::Ride},
    {30, VoiceId::OpenHat, 106, CymbalMode::Ride},
    {32, VoiceId::Kick, 112, CymbalMode::Ride},
    {32, VoiceId::ClosedHat, 94, CymbalMode::Crash},
    {32, VoiceId::Cymbal, 108, CymbalMode::Crash},
    {34, VoiceId::ClosedHat, 68, CymbalMode::Crash},
    {36, VoiceId::Kick, 90, CymbalMode::Crash},
    {36, VoiceId::Snare, 100, CymbalMode::Crash},
    {36, VoiceId::ClosedHat, 80, CymbalMode::Crash},
    {38, VoiceId::ClosedHat, 60, CymbalMode::Crash},
    {40, VoiceId::Kick, 106, CymbalMode::Crash},
    {40, VoiceId::ClosedHat, 96, CymbalMode::Crash},
    {42, VoiceId::Kick, 76, CymbalMode::Crash},
    {42, VoiceId::ClosedHat, 66, CymbalMode::Crash},
    {44, VoiceId::Kick, 94, CymbalMode::Crash},
    {44, VoiceId::Snare, 114, CymbalMode::Crash},
    {44, VoiceId::ClosedHat, 86, CymbalMode::Crash},
    {46, VoiceId::ClosedHat, 58, CymbalMode::Crash},
    {46, VoiceId::OpenHat, 100, CymbalMode::Crash},
    {48, VoiceId::Kick, 118, CymbalMode::Crash},
    {48, VoiceId::ClosedHat, 98, CymbalMode::Ride},
    {48, VoiceId::Cymbal, 94, CymbalMode::Ride},
    {50, VoiceId::ClosedHat, 64, CymbalMode::Ride},
    {52, VoiceId::Kick, 92, CymbalMode::Ride},
    {52, VoiceId::Clap, 74, CymbalMode::Ride},
    {52, VoiceId::ClosedHat, 82, CymbalMode::Ride},
    {54, VoiceId::ClosedHat, 60, CymbalMode::Ride},
    {54, VoiceId::OpenHat, 82, CymbalMode::Ride},
    {56, VoiceId::Kick, 102, CymbalMode::Ride},
    {56, VoiceId::ClosedHat, 92, CymbalMode::Ride},
    {56, VoiceId::Cymbal, 78, CymbalMode::Ride},
    {58, VoiceId::ClosedHat, 68, CymbalMode::Ride},
    {60, VoiceId::Kick, 88, CymbalMode::Ride},
    {60, VoiceId::Clap, 92, CymbalMode::Ride},
    {60, VoiceId::ClosedHat, 88, CymbalMode::Ride},
    {62, VoiceId::ClosedHat, 62, CymbalMode::Ride},
    {62, VoiceId::OpenHat, 108, CymbalMode::Ride},
}};

std::uint32_t sampleAtStep(std::uint32_t step) {
    const std::uint64_t numerator =
        static_cast<std::uint64_t>(step) * kSampleRate * 60U;
    const std::uint32_t denominator = kTempoBpm * 4U;
    return static_cast<std::uint32_t>(
        (numerator + denominator / 2U) / denominator);
}

void writeU16(std::ofstream& file, std::uint16_t value) {
    const char bytes[] = {
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> 8) & 0xFFU),
    };
    file.write(bytes, sizeof(bytes));
}

void writeU32(std::ofstream& file, std::uint32_t value) {
    const char bytes[] = {
        static_cast<char>(value & 0xFFU),
        static_cast<char>((value >> 8) & 0xFFU),
        static_cast<char>((value >> 16) & 0xFFU),
        static_cast<char>((value >> 24) & 0xFFU),
    };
    file.write(bytes, sizeof(bytes));
}

bool writeWav(const char* path, const std::vector<std::int16_t>& samples) {
    std::ofstream file(path, std::ios::binary);
    if (!file) {
        std::cerr << "No se pudo crear " << path << '\n';
        return false;
    }

    const std::uint32_t dataSize =
        static_cast<std::uint32_t>(samples.size() * sizeof(samples[0]));
    file.write("RIFF", 4);
    writeU32(file, 36U + dataSize);
    file.write("WAVEfmt ", 8);
    writeU32(file, 16);
    writeU16(file, 1);
    writeU16(file, 1);
    writeU32(file, kSampleRate);
    writeU32(file, kSampleRate * sizeof(samples[0]));
    writeU16(file, sizeof(samples[0]));
    writeU16(file, 16);
    file.write("data", 4);
    writeU32(file, dataSize);
    for (const std::int16_t sample : samples) {
        writeU16(file, static_cast<std::uint16_t>(sample));
    }
    if (!file) {
        std::cerr << "Error al escribir " << path << '\n';
        return false;
    }
    return true;
}

} // namespace

int main() {
    MinimalDrumEngine engine;
    engine.init();
    engine.setDrift(6);
    engine.setVoiceParam(VoiceId::Kick, DrumParam::Decay, 88);
    engine.setVoiceParam(VoiceId::Snare, DrumParam::Decay, 72);
    engine.setVoiceParam(VoiceId::Clap, DrumParam::Decay, 80);
    engine.setVoiceParam(VoiceId::ClosedHat, DrumParam::Decay, 48);
    engine.setVoiceParam(VoiceId::OpenHat, DrumParam::Decay, 100);
    engine.setVoiceParam(VoiceId::Cymbal, DrumParam::Decay, 96);

    constexpr std::uint32_t totalPatternSteps =
        kPhraseSteps * kPhraseRepeats;
    const std::uint32_t patternSamples = sampleAtStep(totalPatternSteps);
    const std::size_t totalSamples =
        static_cast<std::size_t>(kDurationSeconds) * kSampleRate;
    std::vector<std::int16_t> samples(totalSamples);
    std::size_t eventIndex = 0;
    std::uint32_t phraseIndex = 0;

    for (std::size_t sample = 0; sample < totalSamples; ++sample) {
        while (phraseIndex < kPhraseRepeats &&
               sampleAtStep(
                   phraseIndex * kPhraseSteps + kPattern[eventIndex].step) ==
                   sample) {
            const Event& event = kPattern[eventIndex++];
            if (event.voice == VoiceId::Cymbal) {
                engine.setCymbalMode(event.cymbalMode);
            }
            engine.triggerVoice(event.voice, event.velocity);
            if (eventIndex == kPattern.size()) {
                eventIndex = 0;
                ++phraseIndex;
            }
        }
        samples[sample] = engine.renderSample();
    }

    constexpr char kOutputPath[] = "tools/host_tests/drums_demo.wav";
    if (!writeWav(kOutputPath, samples)) {
        return 1;
    }

    std::cout << "WAV creado: " << kOutputPath << " ("
              << samples.size() << " muestras, " << kSampleRate
              << " Hz, 16-bit PCM mono, 126 BPM, "
              << kPhraseRepeats * kBarsPerPhrase
              << " compases + "
              << static_cast<double>(totalSamples - patternSamples) /
                     kSampleRate
              << " s de cola)\n";
    return 0;
}
