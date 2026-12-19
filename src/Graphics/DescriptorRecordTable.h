#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <vector>

// Generation-keyed per-slot records and striped locking ported from
// HelaFaye/Belobug-HUD-Audit-Handoff crates/victory-gpu/src/descriptor/host.rs
// at 8f27949d74de1da2caf8aa597fdcd328b85ea906.
// Source licence: GPL-3.0-or-later. This C++ adaptation is not yet wired into
// the D3D12 descriptor mirror; consumers must keep a SlotGuard while changing
// record and descriptor/resource lifetime state together.

namespace OpenEra::Graphics
{
class DescriptorRecordTable
{
public:
    static constexpr uint32_t kLockCount = 1U << 14;

    class SlotGuard
    {
    public:
        SlotGuard(const SlotGuard&) = delete;
        SlotGuard& operator=(const SlotGuard&) = delete;
        SlotGuard(SlotGuard&&) noexcept = default;
        SlotGuard& operator=(SlotGuard&&) noexcept = default;
        ~SlotGuard() = default;

        // The per-slot key, loaded atomically. Zero can be used as an empty
        // record key; callers choose the key encoding.
        [[nodiscard]] uint64_t Get() const noexcept;

        // Updates the key while this guard owns the slot's stripe lock.
        void Set(uint64_t key) noexcept;

    private:
        friend class DescriptorRecordTable;
        SlotGuard(std::atomic<std::uint64_t>& key, std::mutex& stripe);

        std::unique_lock<std::mutex> m_lock;
        std::atomic<std::uint64_t>* m_key = nullptr;
    };

    explicit DescriptorRecordTable(uint32_t slotCount);

    DescriptorRecordTable(const DescriptorRecordTable&) = delete;
    DescriptorRecordTable& operator=(const DescriptorRecordTable&) = delete;
    DescriptorRecordTable(DescriptorRecordTable&&) = delete;
    DescriptorRecordTable& operator=(DescriptorRecordTable&&) = delete;
    ~DescriptorRecordTable() = default;

    // Lock-free atomic lookup for fast-path checks. A record may change
    // immediately after this read; acquire Lock(slot) and recheck before
    // making lifetime-sensitive decisions.
    [[nodiscard]] std::optional<uint64_t> Get(uint32_t slot) const noexcept;

    // Locks one of 16,384 stripes for this slot. Neighbouring slots are
    // distributed by a multiplicative hash. Invalid slots return no guard.
    [[nodiscard]] std::optional<SlotGuard> Lock(uint32_t slot);

    [[nodiscard]] uint32_t Size() const noexcept { return m_slotCount; }

private:
    [[nodiscard]] static constexpr uint32_t StripeIndex(uint32_t slot) noexcept
    {
        constexpr uint32_t kMultiplier = 0x9E37'79B1U;
        constexpr uint32_t kShift = 32U - 14U;
        return (slot * kMultiplier) >> kShift;
    }

    uint32_t m_slotCount = 0;
    std::vector<std::atomic<std::uint64_t>> m_keys;
    std::vector<std::mutex> m_locks;
};
} // namespace OpenEra::Graphics
