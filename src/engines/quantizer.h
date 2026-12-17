#pragma once

#include <cstddef>
#include <cstdint>

namespace openmodular {

struct ScaleDefinition {
    const char* name;
    std::uint16_t mask;
};

class Quantizer {
public:
    Quantizer();
    Quantizer(float countsPerVolt, std::int32_t offsetCounts);

    void setScaleIndex(std::size_t idx);
    const char* getScaleName() const;
    std::size_t getScaleCount() const;
    void setCustomMask(std::uint16_t mask);
    void setRootNote(std::uint8_t semitone);
    void setCountsPerVolt(float countsPerVolt);
    void setOffsetCounts(std::int32_t offsetCounts);

    int quantizeSemitone(int semitone) const;
    std::uint16_t semitoneToDacRaw(int semitone) const;

private:
    std::uint16_t scaleMask_;
    const char* scaleName_;
    std::uint8_t rootNote_;
    float countsPerVolt_;
    std::int32_t offsetCounts_;
};

} // namespace openmodular
