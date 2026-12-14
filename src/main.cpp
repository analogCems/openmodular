#include <Arduino.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "engines/midi_to_cv_engine.h"

openmodular::MidiToCvEngine midiEngine;
openmodular::MidiUart midiUart;
DAC8551 dac;
std::uint32_t nextSampleUs = 0;
std::uint32_t lastLedToggleMs = 0;
bool ledState = false;

void setup() {
    constexpr std::uint8_t kGateOutPin = 15;
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    dac.begin();
    midiUart.begin();
    pinMode(kGateOutPin, OUTPUT);
    digitalWrite(kGateOutPin, LOW);
    midiEngine.init();
    nextSampleUs = micros();
}

void loop() {
    constexpr std::uint32_t kLedIntervalMs = 500;
    constexpr std::uint8_t kGateOutPin = 15;
    constexpr std::uint32_t kSamplePeriodUs = 1000;
    static std::uint16_t lastCv = 0xFFFF;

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

    openmodular::MidiUartMessage message{};
    while (midiUart.readMessage(message)) {
        midiEngine.onMidiMessage(message.status, message.data1, message.data2);
    }

    const std::uint32_t nowUs = micros();
    if (static_cast<std::int32_t>(nowUs - nextSampleUs) >= 0) {
        nextSampleUs += kSamplePeriodUs;
        midiEngine.processSample(0.0f);
        const std::uint16_t cv = midiEngine.getCvRaw();
        if (cv != lastCv) {
            dac.writeRaw(cv);
            lastCv = cv;
        }
        digitalWrite(kGateOutPin, midiEngine.getGate() ? HIGH : LOW);
    }
}
