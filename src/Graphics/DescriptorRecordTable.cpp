#include "Graphics/DescriptorRecordTable.h"

#include <utility>

namespace OpenEra::Graphics
{
DescriptorRecordTable::SlotGuard::SlotGuard(std::atomic<std::uint64_t>& key, std::mutex& stripe)
    : m_lock(stripe)
    , m_key(&key)
{
}

uint64_t DescriptorRecordTable::SlotGuard::Get() const noexcept
{
    return m_key->load(std::memory_order_acquire);
}

void DescriptorRecordTable::SlotGuard::Set(uint64_t key) noexcept
{
    m_key->store(key, std::memory_order_release);
}

DescriptorRecordTable::DescriptorRecordTable(uint32_t slotCount)
    : m_slotCount(slotCount)
    , m_keys(slotCount)
    , m_locks(std::make_unique<std::mutex[]>(kLockCount))
{
    for (uint32_t slot = 0; slot < m_slotCount; ++slot)
    {
        m_keys.at(slot).store(0, std::memory_order_relaxed);
    }
}

uint32_t DescriptorRecordTable::StripeIndex(uint32_t slot) noexcept
{
    // Match VIctory's 32-bit multiplicative hash, including unsigned wraparound.
    constexpr uint32_t kMultiplier = 0x9E37'79B1U;
    constexpr uint32_t kShift = 32U - 14U;
    return (slot * kMultiplier) >> kShift;
}

std::optional<uint64_t> DescriptorRecordTable::Get(uint32_t slot) const noexcept
{
    if (slot >= m_slotCount)
    {
        return std::nullopt;
    }
    return m_keys.at(slot).load(std::memory_order_acquire);
}

std::optional<DescriptorRecordTable::SlotGuard> DescriptorRecordTable::Lock(uint32_t slot)
{
    if (slot >= m_slotCount)
    {
        return std::nullopt;
    }
    return SlotGuard(m_keys.at(slot), m_locks[StripeIndex(slot)]);
}
} // namespace OpenEra::Graphics
