#include "midi_usb.h"

#include <MIDIUSB.h>
#include <USB.h>
#include <hardware/sync.h>

namespace {

class PreRegisteredMidi final : public MIDI_ {
public:
    bool registerBeforeUsb() {
        if (_running) {
            return true;
        }

        _epIn = USB.registerEndpointIn();
        _epOut = USB.registerEndpointOut();
        if (_epIn == 0 || _epOut == 0) {
            return false;
        }

        _strID = USB.registerString("OpenModular MIDI");
        _cableStrID[0] = USB.registerString("virtual-cable");
        _id = USB.registerInterface(
            2,
            _cb,
            this,
            TUD_MIDI_DESC_HEAD_LEN +
                TUD_MIDI_DESC_JACK_LEN * _cables +
                2 * TUD_MIDI_DESC_EP_LEN(_cables),
            3,
            1u << 16);
        if (_id == 0) {
            return false;
        }

        _running = true;
        return true;
    }
};

PreRegisteredMidi midiDevice;

} // namespace

namespace openmodular {

bool MidiUsb::registerBeforeUsb() {
    return midiDevice.registerBeforeUsb();
}

void MidiUsb::poll() {
    while (midiDevice.available() > 0) {
        const midiEventPacket_t packet = midiDevice.read();
        const std::uint8_t status = packet.byte1;
        const std::uint8_t type = status & 0xF0;
        if (type == 0x80 || type == 0x90 || type == 0xE0) {
            enqueue({status, packet.byte2, packet.byte3});
        }
    }
}

bool MidiUsb::enqueue(const MidiMessage& message) {
    const std::size_t head = head_;
    const std::size_t nextHead = (head + 1) & kQueueMask;
    const std::size_t tail = tail_;
    __dmb();
    if (nextHead == tail) {
        droppedMessages_.fetch_add(1, std::memory_order_relaxed);
        return false;
    }

    queue_[head] = message;
    __dmb();
    head_ = nextHead;
    return true;
}

bool MidiUsb::readMessage(MidiMessage& message) {
    const std::size_t tail = tail_;
    const std::size_t head = head_;
    __dmb();
    if (tail == head) {
        return false;
    }

    message = queue_[tail];
    __dmb();
    tail_ = (tail + 1) & kQueueMask;
    return true;
}

std::uint32_t MidiUsb::droppedMessages() const {
    return droppedMessages_.load(std::memory_order_relaxed);
}

} // namespace openmodular
