#pragma once

#include <cstddef>
#include <cstdint>

namespace openmodular {

struct alignas(4) MidiUartMessage {
    std::uint8_t status;
    std::uint8_t data1;
    std::uint8_t data2;
};

class alignas(4) MidiUart {
public:
    void begin();
    void poll();
    bool readMessage(MidiUartMessage& message);
    std::uint32_t getDroppedCount() const;

private:
    static constexpr std::size_t kQueueSize = 128;
    static constexpr std::size_t kQueueMask = kQueueSize - 1;
    static_assert((kQueueSize & (kQueueSize - 1)) == 0,
                  "MIDI queue size must be a power of two");

    static std::uint8_t dataLength(std::uint8_t status);
    void processByte(std::uint8_t byte);
    bool enqueue(const MidiUartMessage& message);

    MidiUartMessage queue_[kQueueSize]{};
    volatile std::size_t head_ = 0;
    volatile std::size_t tail_ = 0;
    volatile std::uint32_t droppedCount_ = 0;

    std::uint8_t runningStatus_ = 0;
    std::uint8_t currentStatus_ = 0;
    std::uint8_t expectedDataBytes_ = 0;
    std::uint8_t receivedDataBytes_ = 0;
    std::uint8_t firstDataByte_ = 0;
    std::uint8_t secondDataByte_ = 0;
    bool inSysEx_ = false;
};

} // namespace openmodular
