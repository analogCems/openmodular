#include <Arduino.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "hal/midi_usb.h"
#include "engines/minimal_drum_engine.h"

namespace {

constexpr std::uint8_t kGateOutPin = 15;
constexpr std::uint32_t kSampleRateHz = 48000;
constexpr std::uint32_t kMicrosPerSecond = 1000000;
constexpr std::uint16_t kGatePulseSamples = 2400;

bool isValidDrumNoteOn(
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2) {
    if ((status & 0xF0U) != 0x90U || (data2 & 0x7FU) == 0) {
        return false;
    }

    switch (data1 & 0x7FU) {
    case 36:
    case 38:
    case 39:
    case 42:
    case 46:
    case 49:
    case 51:
        return true;
    default:
        return false;
    }
}

void processMidiMessage(
    openmodular::MinimalDrumEngine& engine,
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2,
    std::uint16_t& gatePulseSamples) {
    engine.onMidiMessage(status, data1, data2);
    if (isValidDrumNoteOn(status, data1, data2)) {
        gatePulseSamples = kGatePulseSamples;
        digitalWrite(kGateOutPin, HIGH);
    }
}

} // namespace

openmodular::MinimalDrumEngine drumEngine;
openmodular::MidiUart midiUart;
openmodular::MidiUsb midiUsb;
DAC8551 dac;
std::uint32_t nextSampleUs = 0;
std::uint32_t samplePeriodRemainder = 0;
std::uint32_t lastLedToggleMs = 0;
bool ledState = false;

void setup() {
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    midiUart.begin();
    midiUsb.begin();
    pinMode(kGateOutPin, OUTPUT);
    digitalWrite(kGateOutPin, LOW);
}

void loop() {
    constexpr std::uint32_t kLedIntervalMs = 500;

    const std::uint32_t nowMs = millis();
    if (static_cast<std::uint32_t>(nowMs - lastLedToggleMs) >= kLedIntervalMs) {
        lastLedToggleMs = nowMs;
        ledState = !ledState;
        digitalWrite(LED_BUILTIN, ledState ? HIGH : LOW);
    }

    if (millis() < 1500) {
        return;
    }

    midiUart.poll();
    midiUsb.poll();
}

void loop1() {
    constexpr std::size_t kBlockSize = 32;
    static bool initialized = false;
    static std::int16_t audioBlock[kBlockSize];
    static std::uint16_t gatePulseSamples = 0;
    static std::uint16_t lastDacSample = 0x8000;

    if (millis() < 1500) {
        return;
    }

    if (!initialized) {
        dac.begin();
        dac.writeRaw(0x8000);
        drumEngine.init();
        nextSampleUs = micros();
        samplePeriodRemainder = 0;
        initialized = true;
    }

    openmodular::MidiUartMessage uartMessage{};
    while (midiUart.readMessage(uartMessage)) {
        processMidiMessage(
            drumEngine,
            uartMessage.status,
            uartMessage.data1,
            uartMessage.data2,
            gatePulseSamples);
    }

    openmodular::MidiUsbMessage usbMessage{};
    while (midiUsb.readMessage(usbMessage)) {
        processMidiMessage(
            drumEngine,
            usbMessage.status,
            usbMessage.data1,
            usbMessage.data2,
            gatePulseSamples);
    }

    const std::uint32_t nowUs = micros();
    if (static_cast<std::int32_t>(nowUs - nextSampleUs) >= 0) {
        drumEngine.renderBlock(audioBlock, kBlockSize);
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            while (static_cast<std::int32_t>(micros() - nextSampleUs) < 0) {
            }
            const std::uint16_t dacSample = static_cast<std::uint16_t>(
                static_cast<std::int32_t>(audioBlock[i]) + 32768);
            if (dacSample != lastDacSample) {
                dac.writeRaw(dacSample);
                lastDacSample = dacSample;
            }

            if (gatePulseSamples > 0) {
                --gatePulseSamples;
                if (gatePulseSamples == 0) {
                    digitalWrite(kGateOutPin, LOW);
                }
            }

            samplePeriodRemainder += kMicrosPerSecond;
            nextSampleUs += samplePeriodRemainder / kSampleRateHz;
            samplePeriodRemainder %= kSampleRateHz;
        }
    }
}
