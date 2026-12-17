#include "midi_uart.h"

#include <Arduino.h>
#include <hardware/sync.h>

namespace openmodular {

void MidiUart::begin() {
    Serial1.setRX(1);
    Serial1.begin(31250);
}

void MidiUart::poll() {
    while (Serial1.available() > 0) {
        const int incoming = Serial1.read();
        if (incoming >= 0) {
            processByte(static_cast<std::uint8_t>(incoming));
        }
    }
}

std::uint8_t MidiUart::dataLength(std::uint8_t status) {
    const std::uint8_t type = status & 0xF0;
    return type == 0xC0 || type == 0xD0 ? 1 : 2;
}

void MidiUart::processByte(std::uint8_t byte) {
    if (inSysEx_) {
        if (byte >= 0x80) {
            inSysEx_ = false;
            if (byte == 0xF7) {
                return;
            }
        } else {
            return;
        }
    }

    if (byte >= 0xF8) {
        return;
    }

    if ((byte & 0x80) != 0) {
        receivedDataBytes_ = 0;
        currentStatus_ = 0;
        expectedDataBytes_ = 0;

        if (byte <= 0xEF) {
            runningStatus_ = byte;
            currentStatus_ = byte;
            expectedDataBytes_ = dataLength(byte);
        } else {
            runningStatus_ = 0;
            if (byte == 0xF0) {
                inSysEx_ = true;
            }
        }
        return;
    }

    if (currentStatus_ == 0) {
        if (runningStatus_ == 0) {
            return;
        }
        currentStatus_ = runningStatus_;
        expectedDataBytes_ = dataLength(runningStatus_);
    }

    if (receivedDataBytes_ == 0) {
        firstDataByte_ = byte;
    } else {
        secondDataByte_ = byte;
    }
    ++receivedDataBytes_;

    if (receivedDataBytes_ < expectedDataBytes_) {
        return;
    }

    const std::uint8_t type = currentStatus_ & 0xF0;
    if (type == 0x80 || type == 0x90 || type == 0xB0 || type == 0xE0) {
        enqueue({currentStatus_, firstDataByte_, secondDataByte_});
    }

    receivedDataBytes_ = 0;
    if (runningStatus_ != 0) {
        currentStatus_ = runningStatus_;
        expectedDataBytes_ = dataLength(runningStatus_);
    } else {
        currentStatus_ = 0;
        expectedDataBytes_ = 0;
    }
}

bool MidiUart::enqueue(const MidiUartMessage& message) {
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

bool MidiUart::readMessage(MidiUartMessage& message) {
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

std::uint32_t MidiUart::getDroppedCount() const {
    __dmb();
    return droppedCount_;
}

} // namespace openmodular
