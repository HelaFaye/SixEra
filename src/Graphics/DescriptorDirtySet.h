#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <vector>

// Dirty-slot tracking ported from HelaFaye/Belobug-HUD-Audit-Handoff
// crates/victory-gpu/src/descriptor/host.rs at 8f27949d74de1da2caf8aa597fdcd328b85ea906.
// Source licence: GPL-3.0-or-later. This C++ adaptation preserves the atomic bitset
// semantics and is not yet wired into the runtime descriptor mirror.

namespace OpenEra::Graphics
{
class DescriptorDirtySet
{
public:
    explicit DescriptorDirtySet(uint32_t slotCount);

    DescriptorDirtySet(const DescriptorDirtySet&) = delete;
    DescriptorDirtySet& operator=(const DescriptorDirtySet&) = delete;
    DescriptorDirtySet(DescriptorDirtySet&&) = delete;
    DescriptorDirtySet& operator=(DescriptorDirtySet&&) = delete;
    ~DescriptorDirtySet() = default;

    // Marks a descriptor slot as changed. False means that slot is out of range.
    [[nodiscard]] bool Mark(uint32_t slot) noexcept;

    // Clears one slot and returns whether it was previously marked.
    [[nodiscard]] bool Remove(uint32_t slot) noexcept;

    // Returns marked slots in ascending order whose bit position is set in the
    // same 64-bit mask in every word. The set is not changed.
    [[nodiscard]] std::vector<uint32_t> All(uint64_t mask = ~uint64_t{0}) const;

    // Returns the round-robin partition of marked slots. For example, 4 parts
    // select bit positions 0,4,...; 1,5,...; 2,6,...; or 3,7,... in each word.
    // Invalid partitions return an empty vector. The set is not changed.
    [[nodiscard]] std::vector<uint32_t> Part(uint32_t parts, uint32_t part) const;

    // Returns all marked slots and clears them atomically. A concurrent mark
    // racing an exchange remains set for this call or the next one.
    [[nodiscard]] std::vector<uint32_t> Take();

    [[nodiscard]] uint32_t Size() const noexcept { return m_slotCount; }

private:
    static void Append(uint32_t word, uint64_t bits, std::vector<uint32_t>& slots);

    uint32_t m_slotCount = 0;
    std::size_t m_wordCount = 0;
    std::vector<std::atomic<std::uint64_t>> m_words;
};
} // namespace OpenEra::Graphics
