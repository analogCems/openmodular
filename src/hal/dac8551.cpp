#include "dac8551.h"

#include <SPI.h>

void DAC8551::begin() {
    SPI.setSCK(18);
    SPI.setTX(19);
    SPI.begin();

    pinMode(kChipSelectPin, OUTPUT);
    digitalWrite(kChipSelectPin, HIGH);
    writeRaw(0x8000);
}

void DAC8551::writeRaw(uint16_t value) {
    if (hasWrittenValue_ && lastValue_ == value) {
        return;
    }

    SPI.beginTransaction(SPISettings(8000000, MSBFIRST, SPI_MODE1));
    digitalWrite(kChipSelectPin, LOW);
    SPI.transfer(0x00);
    SPI.transfer(static_cast<uint8_t>(value >> 8));
    SPI.transfer(static_cast<uint8_t>(value & 0xFF));
    digitalWrite(kChipSelectPin, HIGH);
    SPI.endTransaction();
    lastValue_ = value;
    hasWrittenValue_ = true;
}
