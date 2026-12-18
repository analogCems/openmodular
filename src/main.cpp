#include <Arduino.h>

#include <hardware/sync.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "hal/midi_usb.h"
#include "engines/minimal_drum_engine.h"

openmodular::MinimalDrumEngine drumEngine;
openmodular::MidiUart midiUart;
openmodular::MidiUsb midiUsb;
DAC8551 dac;

namespace {

constexpr std::uint8_t kGateOutPin = 15;
constexpr std::uint16_t kGatePulseSamples = 2400;
constexpr std::size_t kBlockSize = 32;
constexpr std::size_t kAudioQueueSize = 128;
constexpr std::size_t kAudioQueueMask = kAudioQueueSize - 1;
constexpr std::size_t kAudioQueueTarget = kAudioQueueSize / 2;
// Five 21 us periods and one 20 us period total 125 us for six samples.
constexpr std::uint32_t kAudioPeriodsUs[] = {
    21, 21, 21, 21, 21, 20
};

static_assert((kAudioQueueSize & kAudioQueueMask) == 0,
              "Audio queue size must be a power of two");

alignas(4) std::uint16_t audioQueue[kAudioQueueSize]{};
volatile std::size_t audioHead = 0;
volatile std::size_t audioTail = 0;
std::size_t audioPeriodIndex = 0;
volatile std::uint16_t gatePulseSamples = 0;
std::uint32_t nextSampleUs = 0;
std::uint16_t lastDacSample = 0x8000;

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

void fillAudioQueue(std::int16_t* audioBlock) {
    std::size_t tail = audioTail;
    std::size_t head = audioHead;
    __dmb();
    const std::size_t queued = (head - tail) & kAudioQueueMask;
    if (queued > kAudioQueueTarget) {
        return;
    }

    drumEngine.renderBlock(audioBlock, kBlockSize);
    head = audioHead;
    __dmb();
    for (std::size_t i = 0; i < kBlockSize; ++i) {
        const std::uint16_t sample = static_cast<std::uint16_t>(
            static_cast<std::int32_t>(audioBlock[i]) + 32768);
        const std::size_t nextHead = (head + 1) & kAudioQueueMask;
        __dmb();
        if (nextHead == audioTail) {
            break;
        }
        audioQueue[head] = sample;
        __dmb();
        head = nextHead;
        audioHead = head;
    }
}

void processMidiMessage(
    openmodular::MinimalDrumEngine& engine,
    std::uint8_t status,
    std::uint8_t data1,
    std::uint8_t data2,
    volatile std::uint16_t& gatePulseSamples) {
    engine.onMidiMessage(status, data1, data2);
    if (isValidDrumNoteOn(status, data1, data2)) {
        gatePulseSamples = kGatePulseSamples;
        __dmb();
        digitalWrite(kGateOutPin, HIGH);
    }
}

} // namespace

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
    static bool engineInitialized = false;
    static std::int16_t audioBlock[kBlockSize];

    const std::uint32_t nowMs = millis();
    if (static_cast<std::uint32_t>(nowMs - lastLedToggleMs) >= kLedIntervalMs) {
        lastLedToggleMs = nowMs;
        ledState = !ledState;
        digitalWrite(LED_BUILTIN, ledState ? HIGH : LOW);
    }

    if (millis() < 1500) {
        return;
    }

    if (!engineInitialized) {
        drumEngine.init();
        engineInitialized = true;
    }

    midiUart.poll();
    midiUsb.poll();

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

    fillAudioQueue(audioBlock);
}

void loop1() {
    static bool initialized = false;

    if (millis() < 1500) {
        return;
    }

    if (!initialized) {
        dac.begin();
        dac.writeRaw(0x8000);
        lastDacSample = 0x8000;
        audioPeriodIndex = 0;
        nextSampleUs = micros();
        initialized = true;
    }

    const std::uint32_t nowUs = micros();
    if (static_cast<std::int32_t>(nowUs - nextSampleUs) >= 0) {
        std::size_t tail = audioTail;
        const std::size_t head = audioHead;
        __dmb();
        if (tail != head) {
            const std::uint16_t sample = audioQueue[tail];
            if (sample != lastDacSample) {
                dac.writeRaw(sample);
                lastDacSample = sample;
            }
            __dmb();
            audioTail = (tail + 1) & kAudioQueueMask;
        } else if (lastDacSample != 0x8000) {
            dac.writeRaw(0x8000);
            lastDacSample = 0x8000;
        }

        if (gatePulseSamples > 0) {
            gatePulseSamples = static_cast<std::uint16_t>(
                gatePulseSamples - 1U);
            if (gatePulseSamples == 0) {
                digitalWrite(kGateOutPin, LOW);
            }
        }

        nextSampleUs += kAudioPeriodsUs[audioPeriodIndex];
        audioPeriodIndex =
            (audioPeriodIndex + 1) %
            (sizeof(kAudioPeriodsUs) / sizeof(kAudioPeriodsUs[0]));
    }

}
