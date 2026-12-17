#include <Arduino.h>

#include "hal/dac8551.h"
#include "hal/midi_uart.h"
#include "hal/midi_usb.h"

#ifndef ENGINE_BRAIDS
#ifndef ENGINE_MIDI_CV
#define ENGINE_BRAIDS
#endif
#endif

#if defined(ENGINE_BRAIDS) && defined(ENGINE_MIDI_CV)
#error "Select exactly one engine: ENGINE_BRAIDS or ENGINE_MIDI_CV"
#endif

#ifdef ENGINE_BRAIDS
#include "engines/braids_engine.h"
#else
#include "engines/midi_to_cv_engine.h"
#endif

#include <hardware/sync.h>
#include <pico/time.h>

#ifdef ENGINE_BRAIDS
openmodular::BraidsEngine synthEngine;
#else
openmodular::MidiToCvEngine synthEngine;
#endif
openmodular::MidiUart midiUart;
openmodular::MidiUsb midiUsb;
DAC8551 dac;
std::uint32_t lastLedToggleMs = 0;
bool ledState = false;

namespace {

constexpr std::size_t kAudioQueueSize = 128;
constexpr std::size_t kAudioQueueMask = kAudioQueueSize - 1;
constexpr std::size_t kBlockSize = 32;
constexpr std::uint32_t kAudioPeriodsUs[] = {
    21, 21, 21, 21, 21, 20
};

alignas(4) std::uint16_t audioQueue[kAudioQueueSize]{};
volatile std::size_t audioHead = 0;
volatile std::size_t audioTail = 0;
std::size_t audioPeriodIndex = 0;
alarm_pool_t* audioAlarmPool = nullptr;

int64_t audioTimerCallback(alarm_id_t, void*);

void scheduleNextAudioSample() {
    if (audioAlarmPool == nullptr) {
        return;
    }

    const std::uint32_t periodUs =
        kAudioPeriodsUs[audioPeriodIndex];
    audioPeriodIndex =
        (audioPeriodIndex + 1) %
        (sizeof(kAudioPeriodsUs) / sizeof(kAudioPeriodsUs[0]));
    alarm_pool_add_alarm_in_us(
        audioAlarmPool,
        periodUs,
        audioTimerCallback,
        nullptr,
        true);
}

int64_t audioTimerCallback(alarm_id_t, void*) {
    scheduleNextAudioSample();

    const std::size_t tail = audioTail;
    const std::size_t head = audioHead;
    __dmb();
    if (tail != head) {
        dac.writeRaw(audioQueue[tail]);
        __dmb();
        audioTail = (tail + 1) & kAudioQueueMask;
    }

    return 0;
}

} // namespace

void setup() {
    constexpr std::uint8_t kGateOutPin = 15;
    pinMode(LED_BUILTIN, OUTPUT);
    digitalWrite(LED_BUILTIN, LOW);
    midiUart.begin();
    midiUsb.begin();
    dac.begin();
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
    static bool initialized = false;
    static std::uint16_t audioBlock[kBlockSize];
    static std::uint32_t lastCvSampleUs = 0;

    if (millis() < 1500) {
        return;
    }

    if (!initialized) {
#ifdef ENGINE_BRAIDS
        synthEngine.init(48000.0f);
        audioAlarmPool = alarm_pool_create(1, 1);
        scheduleNextAudioSample();
#else
        synthEngine.init();
        synthEngine.setSampleRate(1000.0f);
        synthEngine.setMidiChannel(0);
        synthEngine.setCvScaleCountsPerVolt(13107.0f);
        synthEngine.setCvOffsetCounts(0);
        lastCvSampleUs = time_us_32();
#endif
        initialized = true;
    }

    openmodular::MidiUartMessage uartMessage{};
    while (midiUart.readMessage(uartMessage)) {
        synthEngine.onMidiMessage(
            uartMessage.status, uartMessage.data1, uartMessage.data2);
    }

    openmodular::MidiUsbMessage usbMessage{};
    while (midiUsb.readMessage(usbMessage)) {
        synthEngine.onMidiMessage(
            usbMessage.status, usbMessage.data1, usbMessage.data2);
    }

#ifdef ENGINE_BRAIDS
    const std::size_t tail = audioTail;
    const std::size_t head = audioHead;
    __dmb();
    const std::size_t queued =
        (head - tail) & kAudioQueueMask;
    if (queued < kAudioQueueSize / 2) {
        synthEngine.renderBlock(audioBlock, kBlockSize);
        for (std::size_t i = 0; i < kBlockSize; ++i) {
            const std::size_t nextHead =
                (audioHead + 1) & kAudioQueueMask;
            __dmb();
            if (nextHead == audioTail) {
                break;
            }
            audioQueue[audioHead] = audioBlock[i];
            __dmb();
            audioHead = nextHead;
        }
    }
    digitalWrite(kGateOutPin, synthEngine.getGate() ? HIGH : LOW);
#else
    const std::uint32_t nowUs = time_us_32();
    if (static_cast<std::int32_t>(nowUs - lastCvSampleUs) >= 1000) {
        lastCvSampleUs += 1000;
        synthEngine.processSample(0.0f);
        dac.writeRaw(synthEngine.getCvRaw());
        digitalWrite(kGateOutPin, synthEngine.getGate() ? HIGH : LOW);
    }
#endif
}
