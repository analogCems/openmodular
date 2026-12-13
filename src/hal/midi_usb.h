#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace openmodular {

struct MidiMessage {
    std::uint8_t status;
    std::uint8_t data1;
    std::uint8_t data2;
};

class MidiUsb {
public:
    bool registerBeforeUsb();
    void poll();
    bool readMessage(MidiMessage& message);
    std::uint32_t droppedMessages() const;

private:
    static constexpr std::size_t kQueueSize = 32;
    static constexpr std::size_t kQueueMask = kQueueSize - 1;
    static_assert((kQueueSize & (kQueueSize - 1)) == 0,
                  "MIDI queue size must be a power of two");

    bool enqueue(const MidiMessage& message);

    MidiMessage queue_[kQueueSize]{};
    volatile std::size_t head_ = 0;
    volatile std::size_t tail_ = 0;
    std::atomic<std::uint32_t> droppedMessages_{0};
};

} // namespace openmodular
