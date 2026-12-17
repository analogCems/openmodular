#pragma once

#include <Arduino.h>

class DAC8551 {
public:
    void begin();
    void writeRaw(uint16_t value);

private:
    static constexpr uint8_t kChipSelectPin = 17;
    bool hasWrittenValue_ = false;
    uint16_t lastValue_ = 0;
};
