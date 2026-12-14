#pragma once

#include <cstdint>

#include "../app/shared_state.h"

namespace openmodular {

class SynthEngine {
public:
    virtual void init() = 0;
    virtual float processSample(float input) = 0;
    virtual void onMidiMessage(uint8_t status, uint8_t data1, uint8_t data2) = 0;
    virtual void updateParams(const SynthParams& params) = 0;

    virtual void drawUI() = 0;

protected:
    ~SynthEngine() = default;
};

} // namespace openmodular
