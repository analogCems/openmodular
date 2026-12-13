#include <Arduino.h>
#include <pico/stdlib.h>

#include "hal/dac8551.h"
#include "hal/midi_usb.h"
#include "engines/midi_to_cv_engine.h"

DAC8551 dac;
openmodular::MidiUsb midiUsb;
openmodular::MidiToCvEngine midiEngine(1000.0f);
std::uint32_t nextSampleUs = 0;

void initVariant() {
    if (!midiUsb.registerBeforeUsb()) {
        panic("USB MIDI interface registration failed");
    }
}

void setup() {
}

void loop() {
    midiUsb.poll();
}

void setup1() {
    constexpr std::uint8_t kGateOutPin = 15;
    dac.begin();
    pinMode(kGateOutPin, OUTPUT);
    digitalWrite(kGateOutPin, LOW);
    midiEngine.init();
    nextSampleUs = micros();
}

void loop1() {
    constexpr std::uint8_t kGateOutPin = 15;
    constexpr std::uint32_t kSamplePeriodUs = 1000;

    const std::uint32_t now = micros();
    if (static_cast<std::int32_t>(now - nextSampleUs) >= 0) {
        nextSampleUs += kSamplePeriodUs;

        openmodular::MidiMessage message{};
        while (midiUsb.readMessage(message)) {
            midiEngine.onMidiMessage(message.status, message.data1, message.data2);
        }

        midiEngine.processSample(0.0f);
        dac.writeRaw(midiEngine.getCvRaw());
        digitalWrite(kGateOutPin, midiEngine.getGate() ? HIGH : LOW);
    }
}
