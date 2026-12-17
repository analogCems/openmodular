#include <Arduino.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "hal/midi_usb.h"
#include "engines/turing_quantizer_engine.h"

openmodular::TuringQuantizerEngine turingEngine;
openmodular::MidiUart midiUart;
openmodular::MidiUsb midiUsb;
DAC8551 dac;
std::uint32_t lastLedToggleMs = 0;
bool ledState = false;

void setup() {
    constexpr std::uint8_t kGateInPin = 14;
    constexpr std::uint8_t kGateOutPin = 15;
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    midiUart.begin();
    midiUsb.begin();
    pinMode(kGateInPin, INPUT_PULLDOWN);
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
    constexpr std::uint8_t kGateInPin = 14;
    constexpr std::uint8_t kGateOutPin = 15;
    constexpr float kCountsPerVolt = 13107.0f;
    constexpr std::uint8_t kInitialProbability = 25;
    constexpr std::uint8_t kInitialLength = 8;
    constexpr std::size_t kMajorScaleIndex = 1;
    static bool initialized = false;
    static bool hasWrittenCv = false;
    static std::uint16_t lastCvRaw = 0;

    if (millis() < 1500) {
        return;
    }

    if (!initialized) {
        dac.begin();
        turingEngine.init(
            kCountsPerVolt,
            kInitialProbability,
            kInitialLength,
            kMajorScaleIndex);
        initialized = true;
    }

    openmodular::MidiUartMessage uartMessage{};
    while (midiUart.readMessage(uartMessage)) {
        turingEngine.onMidiMessage(
            uartMessage.status, uartMessage.data1, uartMessage.data2);
    }

    openmodular::MidiUsbMessage usbMessage{};
    while (midiUsb.readMessage(usbMessage)) {
        turingEngine.onMidiMessage(
            usbMessage.status, usbMessage.data1, usbMessage.data2);
    }

    turingEngine.clockTick(digitalRead(kGateInPin) == HIGH);

    const std::uint16_t cvRaw = turingEngine.getCvRaw();
    if (!hasWrittenCv || cvRaw != lastCvRaw) {
        dac.writeRaw(cvRaw);
        lastCvRaw = cvRaw;
        hasWrittenCv = true;
    }

    digitalWrite(kGateOutPin, turingEngine.getGate() ? HIGH : LOW);
}
