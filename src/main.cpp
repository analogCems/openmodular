#include <Arduino.h>

#include "hal/dac8551.h"

DAC8551 dac;

constexpr uint16_t testValues[] = {0, 32768, 65535};
size_t testValueIndex = 0;

void setup() {
    dac.begin();
}

void loop() {
    dac.writeRaw(testValues[testValueIndex]);
    testValueIndex = (testValueIndex + 1) % (sizeof(testValues) / sizeof(testValues[0]));
    delay(2000);
}