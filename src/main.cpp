#include <Arduino.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "hal/midi_usb.h"
#include "engines/braids_engine.h"

openmodular::BraidsEngine braidsEngine;
openmodular::MidiUart midiUart;
openmodular::MidiUsb midiUsb;
DAC8551 dac;
std::uint32_t nextSampleUs = 0;
std::uint32_t lastLedToggleMs = 0;
bool ledState = false;

void setup() {
    constexpr std::uint8_t kGateOutPin = 15;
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
    constexpr std::uint8_t kGateOutPin = 15;
    constexpr std::uint32_t kSamplePeriodUs = 21;
    constexpr std::size_t kBlockSize = 32;
    static bool initialized = false;
    static std::uint16_t audioBlock[kBlockSize];

    if (millis() < 1500) {
        return;
    }

    if (!initialized) {
        dac.begin();
        braidsEngine.init(48000.0f);
        nextSampleUs = micros();
        initialized = true;
    }

    openmodular::MidiUartMessage uartMessage{};
    while (midiUart.readMessage(uartMessage)) {
        braidsEngine.onMidiMessage(
            uartMessage.status, uartMessage.data1, uartMessage.data2);
    }

    openmodular::MidiUsbMessage usbMessage{};
    while (midiUsb.readMessage(usbMessage)) {
        braidsEngine.onMidiMessage(
            usbMessage.status, usbMessage.data1, usbMessage.data2);
    }

    const std::uint32_t nowUs = micros();
    if (static_cast<std::int32_t>(nowUs - nextSampleUs) >= 0) {
        braidsEngine.renderBlock(audioBlock, kBlockSize);
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            while (static_cast<std::int32_t>(micros() - nextSampleUs) < 0) {
            }
            dac.writeRaw(audioBlock[i]);
            nextSampleUs += kSamplePeriodUs;
        }
        digitalWrite(kGateOutPin, braidsEngine.getGate() ? HIGH : LOW);
    }
}
