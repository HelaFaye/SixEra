#include "Graphics/DescriptorDirtySet.h"

#include <bit>
#include <utility>

namespace OpenEra::Graphics
{
DescriptorDirtySet::DescriptorDirtySet(uint32_t slotCount)
    : m_slotCount(slotCount)
    , m_wordCount((static_cast<std::size_t>(slotCount) + 63) / 64)
    , m_words(m_wordCount)
{
    for (std::size_t index = 0; index < m_wordCount; ++index)
    {
        m_words.at(index).store(0, std::memory_order_relaxed);
    }
}

bool DescriptorDirtySet::Mark(uint32_t slot) noexcept
{
    if (slot >= m_slotCount)
    {
        return false;
    }

    const auto word = static_cast<std::size_t>(slot / 64);
    const uint64_t bit = uint64_t{1} << (slot % 64);
    m_words.at(word).fetch_or(bit, std::memory_order_acq_rel);
    return true;
}

bool DescriptorDirtySet::Remove(uint32_t slot) noexcept
{
    if (slot >= m_slotCount)
    {
        return false;
    }

    const auto word = static_cast<std::size_t>(slot / 64);
    const uint64_t bit = uint64_t{1} << (slot % 64);
    return (m_words.at(word).fetch_and(~bit, std::memory_order_acq_rel) & bit) != 0;
}

void DescriptorDirtySet::Append(uint32_t word, uint64_t bits, std::vector<uint32_t>& slots)
{
    while (bits != 0)
    {
        uint32_t bit = 0;
        uint64_t first = bits;
        while ((first & 1U) == 0)
        {
            first >>= 1;
            ++bit;
        }
        slots.push_back(word * 64U + bit);
        bits &= bits - 1;
    }
}

std::vector<uint32_t> DescriptorDirtySet::All(uint64_t mask) const
{
    std::vector<uint32_t> slots;
    for (std::size_t word = 0; word < m_wordCount; ++word)
    {
        const uint64_t bits = m_words.at(word).load(std::memory_order_acquire) & mask;
        Append(word, bits, slots);
    }
    return slots;
}

std::vector<uint32_t> DescriptorDirtySet::Part(uint32_t parts, uint32_t part) const
{
    if (parts == 0 || part >= parts || 64 % parts != 0)
    {
        return {};
    }

    uint64_t mask = 0;
    for (uint32_t bit = part; bit < 64; bit += parts)
    {
        mask |= uint64_t{1} << bit;
    }
    return All(mask);
}

std::vector<uint32_t> DescriptorDirtySet::Take()
{
    std::vector<uint32_t> slots;
    for (std::size_t word = 0; word < m_wordCount; ++word)
    {
        const uint64_t bits = m_words.at(word).exchange(0, std::memory_order_acq_rel);
        Append(word, bits, slots);
    }
    return slots;
}
} // namespace OpenEra::Graphics
