#pragma once

#include <cstddef>
#include <cstdint>

namespace openmodular {

struct alignas(4) MidiUsbMessage {
    std::uint8_t status;
    std::uint8_t data1;
    std::uint8_t data2;
};

class alignas(4) MidiUsb {
public:
    void begin();
    void poll();
    bool readMessage(MidiUsbMessage& message);
    std::uint32_t getDroppedCount() const;

private:
    static constexpr std::size_t kQueueSize = 128;
    static constexpr std::size_t kQueueMask = kQueueSize - 1;
    static_assert((kQueueSize & (kQueueSize - 1)) == 0,
                  "MIDI queue size must be a power of two");

    bool enqueue(const MidiUsbMessage& message);

    MidiUsbMessage queue_[kQueueSize]{};
    volatile std::size_t head_ = 0;
    volatile std::size_t tail_ = 0;
    volatile std::uint32_t droppedCount_ = 0;
};

} // namespace openmodular
