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

} // namespace

int main() {
    // 1) Las voces deben terminar (antes del parche quedaban sonando para siempre).
    for (int v = 0; v < MinimalDrumEngine::kVoiceCount; ++v) {
        const auto out = render(static_cast<VoiceId>(v), 0, 4.0);
        char name[96];
        std::snprintf(name, sizeof(name), "voz %d con decay 0 termina antes de 3 s", v);
        check(lastSoundSeconds(out) < 3.0, name, lastSoundSeconds(out));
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
