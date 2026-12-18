// Prueba en PC (sin hardware) de las envolventes de MinimalDrumEngine.
//
// Compilar y ejecutar desde la raiz del repositorio (una sola linea):
//   g++ -std=c++17 -O2 -Wall -Wextra -Isrc/engines tools/host_tests/drum_envelope_test.cpp src/engines/minimal_drum_engine.cpp src/engines/noise_engine.cpp -o /tmp/drum_envelope_test && /tmp/drum_envelope_test

#include "minimal_drum_engine.h"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <vector>

using namespace openmodular;

namespace {

constexpr std::size_t kRate = 48000;
int failures = 0;

void check(bool ok, const char* what, double value) {
    std::printf("%s %-58s (%.2f)\n", ok ? "OK  " : "FAIL", what, value);
    if (!ok) {
        ++failures;
    }
}

double rmsDb(const std::vector<std::int16_t>& v, std::size_t start,
             std::size_t count) {
    double sum = 0;
    std::size_t n = 0;
    for (std::size_t i = start; i < start + count && i < v.size(); ++i, ++n) {
        sum += static_cast<double>(v[i]) * v[i];
    }
    if (n == 0 || sum == 0) {
        return -200.0;
    }
    return 10.0 * std::log10(sum / n / (32767.0 * 32767.0));
}

double goertzelPower(const std::vector<std::int16_t>& samples,
                     std::uint32_t frequencyHz) {
    const double omega = 2.0 * 3.14159265358979323846 * frequencyHz / kRate;
    const double coefficient = 2.0 * std::cos(omega);
    double previous = 0;
    double previous2 = 0;
    for (const std::int16_t sample : samples) {
        const double current =
            static_cast<double>(sample) + coefficient * previous - previous2;
        previous2 = previous;
        previous = current;
    }
    return previous * previous + previous2 * previous2 -
           coefficient * previous * previous2;
}

double lastSoundSeconds(const std::vector<std::int16_t>& v) {
    std::size_t last = 0;
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (v[i] != 0) {
            last = i;
        }
    }
    return static_cast<double>(last) / kRate;
}

std::vector<std::int16_t> render(VoiceId voice, std::uint8_t decay,
                                 double seconds) {
    MinimalDrumEngine e;
    e.init();
    e.setVoiceParam(voice, DrumParam::Decay, decay);
    e.triggerVoice(voice, 127);
    std::vector<std::int16_t> out(static_cast<std::size_t>(seconds * kRate));
    e.renderBlock(out.data(), out.size());
    return out;
}

std::vector<std::int16_t> renderSnareWithTone(std::uint8_t tone) {
    MinimalDrumEngine e;
    e.init();
    e.setDrift(0);
    e.setVoiceParam(VoiceId::Snare, DrumParam::Tone, tone);
    e.setVoiceParam(VoiceId::Snare, DrumParam::Snappy, 127);
    e.triggerVoice(VoiceId::Snare, 127);
    std::vector<std::int16_t> out(kRate / 10);
    e.renderBlock(out.data(), out.size());
    return out;
}

} // namespace

int main() {
    {
        NoiseEngine afterWhite(0x12345678U);
        NoiseEngine untouched(0x12345678U);
        static_cast<void>(afterWhite.processWhite());
        const std::int16_t afterWhiteMetallic = afterWhite.processMetallic();
        const std::int16_t untouchedMetallic = untouched.processMetallic();
        check(afterWhiteMetallic == untouchedMetallic,
              "processWhite no adelanta fases metallic",
              afterWhiteMetallic - untouchedMetallic);
    }

    // 1) Las voces deben terminar (antes del parche quedaban sonando para siempre).
    for (int v = 0; v < MinimalDrumEngine::kVoiceCount; ++v) {
        const auto out = render(static_cast<VoiceId>(v), 0, 4.0);
        char name[96];
        std::snprintf(name, sizeof(name), "voz %d con decay 0 termina antes de 3 s", v);
        check(lastSoundSeconds(out) < 3.0, name, lastSoundSeconds(out));
    }

    {
        constexpr std::size_t kBeforeRetrigger = 2400;
        constexpr std::size_t kWindow = 32;
        MinimalDrumEngine e;
        e.init();
        e.setDrift(0);
        e.setVoiceParam(VoiceId::Kick, DrumParam::Tone, 127);
        e.triggerVoice(VoiceId::Kick, 127);
        std::vector<std::int16_t> before(kBeforeRetrigger);
        e.renderBlock(before.data(), before.size());
        e.triggerVoice(VoiceId::Kick, 127);
        std::vector<std::int16_t> after(kWindow);
        e.renderBlock(after.data(), after.size());
        const double level = rmsDb(after, 0, after.size());
        check(level > -18.0,
              "kick retrigger conserva nivel: RMS primeros 32 samples > -18 dBFS",
              level);
    }

    // 2) La cola larga debe ser exponencial: cymbal decay 127, vel 127
    //    (-40 dB a ~3,9 s -> unos -31 dB a los 3 s respecto al inicio).
    {
        const auto out = render(VoiceId::Cymbal, 127, 6.0);
        const double start = rmsDb(out, 2400, 2400);
        const double at3 = rmsDb(out, 3 * kRate, 2400);
        const double drop = start - at3;
        check(drop > 26.0 && drop < 36.0,
              "cymbal 127: caida a los 3 s entre 26 y 36 dB", drop);
        check(lastSoundSeconds(out) > 3.0,
              "cymbal 127: sigue sonando pasados 3 s",
              lastSoundSeconds(out));
    }

    // 3) Open hat 127 (-40 dB a ~3,3 s): no debe cortarse a ~1,4 s.
    {
        const auto out = render(VoiceId::OpenHat, 127, 6.0);
        check(lastSoundSeconds(out) > 2.5,
              "open hat 127: cola > 2,5 s", lastSoundSeconds(out));
    }

    {
        const auto clap = render(VoiceId::Clap, 80, 0.12);
        const auto snare = render(VoiceId::Snare, 80, 0.12);
        std::int32_t clapPeak = 0;
        std::int32_t snarePeak = 0;
        for (std::size_t i = 0; i < clap.size(); ++i) {
            const std::int32_t clapMagnitude =
                clap[i] < 0 ? -clap[i] : clap[i];
            const std::int32_t snareMagnitude =
                snare[i] < 0 ? -snare[i] : snare[i];
            if (clapMagnitude > clapPeak) {
                clapPeak = clapMagnitude;
            }
            if (snareMagnitude > snarePeak) {
                snarePeak = snareMagnitude;
            }
        }
        const double peakDifference =
            20.0 * std::log10((clapPeak + 1.0) / (snarePeak + 1.0));
        const double rmsDifference =
            rmsDb(clap, 0, clap.size()) - rmsDb(snare, 0, snare.size());
        check(clapPeak < 20000,
              "clap: pico sin alcanzar el limite de salida", clapPeak);
        check(peakDifference > -4.0,
              "clap: pico dentro de 4 dB del snare", peakDifference);
        check(rmsDifference > -6.0 && rmsDifference < 6.0,
              "clap/snare: RMS de 120 ms dentro de 6 dB", rmsDifference);
        const double firstBurstLevel = rmsDb(clap, 0, 240);
        const double secondBurstLevel = rmsDb(clap, 528, 240);
        const double thirdBurstLevel = rmsDb(clap, 1056, 240);
        const double tailLevel = rmsDb(clap, 1584, 240);
        check(firstBurstLevel > -30.0,
              "clap: primera rafaga presente", firstBurstLevel);
        check(secondBurstLevel > -30.0,
              "clap: segunda rafaga presente", secondBurstLevel);
        check(thirdBurstLevel > -30.0,
              "clap: tercera rafaga presente", thirdBurstLevel);
        check(tailLevel > -40.0,
              "clap: cola posterior presente", tailLevel);
    }

    {
        const auto lowTone = renderSnareWithTone(0);
        const auto highTone = renderSnareWithTone(127);
        const double lowBandDifference = 10.0 * std::log10(
            (goertzelPower(lowTone, 500) + 1.0) /
            (goertzelPower(highTone, 500) + 1.0));
        const double secondModeDifference = 10.0 * std::log10(
            (goertzelPower(highTone, 302) + 1.0) /
            (goertzelPower(highTone, 500) + 1.0));
        check(lowBandDifference > 4.0,
              "snare tone alto atenúa 500 Hz frente a tone bajo",
              lowBandDifference);
        check(secondModeDifference > 5.0,
              "snare conserva segundo modo tonal sobre ruido subgrave",
              secondModeDifference);
    }

    // 4) Choke del open hat por el closed hat, incluso en pleno ataque:
    //    pasados 20 ms la mezcla debe ser igual a la del closed hat solo.
    {
        constexpr std::size_t kTrigger = 10;
        constexpr std::size_t kLen = 4800;
        std::vector<std::int16_t> withOpen(kLen), alone(kLen);
        {
            MinimalDrumEngine e;
            e.init();
            e.triggerVoice(VoiceId::OpenHat, 127);
            e.renderBlock(withOpen.data(), kTrigger);
            e.triggerVoice(VoiceId::ClosedHat, 127);
            e.renderBlock(withOpen.data() + kTrigger, kLen - kTrigger);
        }
        {
            MinimalDrumEngine e;
            e.init();
            e.renderBlock(alone.data(), kTrigger);
            e.triggerVoice(VoiceId::ClosedHat, 127);
            e.renderBlock(alone.data() + kTrigger, kLen - kTrigger);
        }
        std::vector<std::int16_t> diff(kLen);
        for (std::size_t i = 0; i < kLen; ++i) {
            diff[i] = static_cast<std::int16_t>(withOpen[i] - alone[i]);
        }
        const double residual = rmsDb(diff, 960, 2400);
        check(residual < -70.0,
              "choke en ataque: open hat residual < -70 dB tras 20 ms",
              residual);
    }

    std::printf("\n%s\n", failures == 0 ? "TODO OK" : "HAY FALLOS");
    return failures == 0 ? 0 : 1;
}
