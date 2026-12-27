#pragma once

#include <bit>
#include <cstdint>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string_view>
#include <vector>

#include "Graphics/DescriptorDirtySet.h"

namespace OpenEra::Graphics::Testing
{
class IDirtySet
{
public:
    virtual ~IDirtySet() = default;

    [[nodiscard]] virtual bool Mark(uint32_t slot) noexcept = 0;
    [[nodiscard]] virtual bool Remove(uint32_t slot) noexcept = 0;
    [[nodiscard]] virtual std::vector<uint32_t> All(uint64_t mask = ~uint64_t{0}) const = 0;
    [[nodiscard]] virtual std::vector<uint32_t> Part(uint32_t parts, uint32_t part) const = 0;
    [[nodiscard]] virtual std::vector<uint32_t> Take() = 0;
    [[nodiscard]] virtual uint32_t Size() const noexcept = 0;
};

// Adapter over the production atomic bitset. This is the reference candidate.
class AtomicBitsetAdapter final : public IDirtySet
{
public:
    explicit AtomicBitsetAdapter(uint32_t slotCount)
        : m_set(slotCount)
    {
    }

    [[nodiscard]] bool Mark(uint32_t slot) noexcept override { return m_set.Mark(slot); }
    [[nodiscard]] bool Remove(uint32_t slot) noexcept override { return m_set.Remove(slot); }
    [[nodiscard]] std::vector<uint32_t> All(uint64_t mask = ~uint64_t{0}) const override
    {
        return m_set.All(mask);
    }
    [[nodiscard]] std::vector<uint32_t> Part(uint32_t parts, uint32_t part) const override
    {
        return m_set.Part(parts, part);
    }
    [[nodiscard]] std::vector<uint32_t> Take() override { return m_set.Take(); }
    [[nodiscard]] uint32_t Size() const noexcept override { return m_set.Size(); }

private:
    DescriptorDirtySet m_set;
};

// Independent mutex-protected bitmap used only as a correctness/performance candidate.
// It does not replace or modify the production atomic implementation.
class MutexBitmapAdapter final : public IDirtySet
{
public:
    explicit MutexBitmapAdapter(uint32_t slotCount)
        : m_slotCount(slotCount)
        , m_words((static_cast<std::size_t>(slotCount) + 63) / 64)
    {
    }

    [[nodiscard]] bool Mark(uint32_t slot) noexcept override
    {
        if (slot >= m_slotCount)
        {
            return false;
        }

        const std::lock_guard lock(m_mutex);
        m_words.at(slot / 64U) |= uint64_t{1} << (slot % 64U);
        return true;
    }

    [[nodiscard]] bool Remove(uint32_t slot) noexcept override
    {
        if (slot >= m_slotCount)
        {
            return false;
        }

        const std::lock_guard lock(m_mutex);
        const uint64_t bit = uint64_t{1} << (slot % 64U);
        uint64_t& word = m_words.at(slot / 64U);
        const bool wasMarked = (word & bit) != 0;
        word &= ~bit;
        return wasMarked;
    }

    [[nodiscard]] std::vector<uint32_t> All(uint64_t mask = ~uint64_t{0}) const override
    {
        const std::lock_guard lock(m_mutex);
        return SelectLocked(mask);
    }

    [[nodiscard]] std::vector<uint32_t> Part(uint32_t parts, uint32_t part) const override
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

        const std::lock_guard lock(m_mutex);
        return SelectLocked(mask);
    }

    [[nodiscard]] std::vector<uint32_t> Take() override
    {
        const std::lock_guard lock(m_mutex);
        std::vector<uint32_t> result = SelectLocked(~uint64_t{0});
        for (uint64_t& word : m_words)
        {
            word = 0;
        }
        return result;
    }

    [[nodiscard]] uint32_t Size() const noexcept override { return m_slotCount; }

private:
    [[nodiscard]] std::vector<uint32_t> SelectLocked(uint64_t mask) const
    {
        std::vector<uint32_t> result;
        for (std::size_t wordIndex = 0; wordIndex < m_words.size(); ++wordIndex)
        {
            uint64_t bits = m_words.at(wordIndex) & mask;
            while (bits != 0)
            {
                const uint32_t bit = static_cast<uint32_t>(std::countr_zero(bits));
                result.push_back(static_cast<uint32_t>((wordIndex * 64) + bit));
                bits &= bits - 1;
            }
        }
        return result;
    }

    uint32_t m_slotCount = 0;
    mutable std::mutex m_mutex;
    std::vector<uint64_t> m_words;
};

[[nodiscard]] inline std::unique_ptr<IDirtySet> CreateDirtySetAdapter(std::string_view candidate, uint32_t slotCount)
{
    if (candidate == "atomic")
    {
        return std::make_unique<AtomicBitsetAdapter>(slotCount);
    }
    if (candidate == "mutex")
    {
        return std::make_unique<MutexBitmapAdapter>(slotCount);
    }
    throw std::invalid_argument("candidate must be 'atomic' or 'mutex'");
}
} // namespace OpenEra::Graphics::Testing
