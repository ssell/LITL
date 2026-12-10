#ifndef LITL_RENDERER_FRAME_BUFFERED_SLOT_WRITES_H__
#define LITL_RENDERER_FRAME_BUFFERED_SLOT_WRITES_H__

#include <cstdint>
#include <vector>

#include "litl-core/assert.hpp"

namespace litl
{
    /// <summary>
    /// Pending writes into a fixed-size array of slots that is duplicated once per frame in flight.
    ///
    /// Used where one logical table (such as the bindless texture table) is backed by several GPU copies, one per frame in flight, and each copy may only be written while the GPU is not reading it.
    ///
    ///     queue(slot, value)      <-- Records the write for every set. Never touches the GPU.
    ///     drain(set, fn)          <-- At a point where `set` is safe to write: calls fn(slot, value) for each pending write, then clears them.
    ///
    /// Writes coalesce per set and per slot: only the last value queued for a slot before a set is drained is reported for that set.
    /// Each set is drained independently, so a write reaches every set exactly once, at that set's own safe point.
    /// </summary>
    template<typename T>
    class FrameBufferedSlotWrites
    {
    public:

        /// <summary>
        /// Sizes the queue. Discards anything pending.
        /// </summary>
        void setup(uint32_t setCount, uint32_t slotCapacity) noexcept
        {
            m_sets.clear();
            m_sets.resize(setCount);

            for (auto& set : m_sets)
            {
                set.values.resize(slotCapacity, T{});
                set.isDirty.resize(slotCapacity, 0u);
            }

            m_slotCapacity = slotCapacity;
        }

        /// <summary>
        /// Releases all sets and pending writes.
        /// </summary>
        void clear() noexcept
        {
            m_sets.clear();
            m_slotCapacity = 0u;
        }

        /// <summary>
        /// Queues a write of value into slot for every set. Replaces any write to the same slot that a set has not drained yet.
        /// </summary>
        void queue(uint32_t slot, T const& value) noexcept
        {
            LITL_ASSERT_MSG(slot < m_slotCapacity, "FrameBufferedSlotWrites slot out of range", );

            for (auto& set : m_sets)
            {
                set.values[slot] = value;

                if (set.isDirty[slot] == 0u)
                {
                    set.isDirty[slot] = 1u;
                    set.dirtySlots.push_back(slot);
                }
            }
        }

        /// <summary>
        /// Calls fn(uint32_t slot, T const& value) for every write pending on the set, in the order the slots were first queued, then clears them.
        /// Only call this when the set is not in use by the GPU.
        /// </summary>
        template<typename Fn>
        void drain(uint32_t setIndex, Fn&& fn) noexcept
        {
            LITL_ASSERT_MSG(setIndex < m_sets.size(), "FrameBufferedSlotWrites set index out of range", );

            auto& set = m_sets[setIndex];

            for (const uint32_t slot : set.dirtySlots)
            {
                fn(slot, static_cast<T const&>(set.values[slot]));
                set.isDirty[slot] = 0u;
            }

            set.dirtySlots.clear();
        }

        /// <summary>
        /// Returns the number of slots with a pending write on the set.
        /// </summary>
        [[nodiscard]] uint32_t pendingCount(uint32_t setIndex) const noexcept
        {
            return (setIndex < m_sets.size()) ? static_cast<uint32_t>(m_sets[setIndex].dirtySlots.size()) : 0u;
        }

        [[nodiscard]] uint32_t setCount() const noexcept
        {
            return static_cast<uint32_t>(m_sets.size());
        }

        [[nodiscard]] uint32_t slotCapacity() const noexcept
        {
            return m_slotCapacity;
        }

    private:

        struct Set
        {
            std::vector<T> values;                  // Latest pending value per slot. Only meaningful where isDirty is set.
            std::vector<uint8_t> isDirty;           // One byte per slot (avoids std::vector<bool>).
            std::vector<uint32_t> dirtySlots;       // Slots with a pending write, in first-queued order.
        };

        std::vector<Set> m_sets;
        uint32_t m_slotCapacity{ 0u };
    };
}

#endif
