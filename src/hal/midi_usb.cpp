#include "midi_usb.h"

#include <MIDIUSB.h>
#include <hardware/sync.h>

namespace openmodular {

void MidiUsb::begin() {
    MidiUSB.begin();
}

void MidiUsb::poll() {
    while (MidiUSB.available() > 0) {
        const midiEventPacket_t packet = MidiUSB.read();
        const std::uint8_t type = packet.byte1 & 0xF0;
        if (type != 0x80 && type != 0x90 && type != 0xB0 && type != 0xE0) {
            continue;
        }

        enqueue({
            packet.byte1,
            static_cast<std::uint8_t>(packet.byte2 & 0x7F),
            static_cast<std::uint8_t>(packet.byte3 & 0x7F)
        });
    }
}

bool MidiUsb::enqueue(const MidiUsbMessage& message) {
    const std::size_t head = head_;
    const std::size_t nextHead = (head + 1) & kQueueMask;
    const std::size_t tail = tail_;
    __dmb();
    if (nextHead == tail) {
        droppedCount_ = droppedCount_ + 1;
        return false;
    }

    queue_[head] = message;
    __dmb();
    head_ = nextHead;
    return true;
}

bool MidiUsb::readMessage(MidiUsbMessage& message) {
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

std::uint32_t MidiUsb::getDroppedCount() const {
    __dmb();
    return droppedCount_;
}

} // namespace openmodular
