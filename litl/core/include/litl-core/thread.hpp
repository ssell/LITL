#ifndef LITL_CORE_THREAD_H__
#define LITL_CORE_THREAD_H__

#include <cstdint>
#include <thread>

#include "litl-core/api.hpp"
#include "litl-core/constants.hpp"

namespace litl
{
    /// <summary>
    /// Provides basic information about the thread this is called from.
    /// </summary>
    struct ThreadInfo
    {
        /// <summary>
        /// The unique std thread id for the thread.
        /// </summary>
        std::thread::id id;

        /// <summary>
        /// The numerical id of the thread, ordered based on ThreadInfo::get() call order.
        /// </summary>
        uint32_t index;

        /// <summary>
        /// If this is a thread running a job, then what index is it.
        /// </summary>
        uint32_t jobIndex{ constants::uint32_null_index };

        /// <summary>
        /// Is this the main thread?
        /// </summary>
        bool mainthread;

        /// <summary>
        /// Retrieves the ThreadInfo for the current thread.
        /// </summary>
        /// <returns></returns>
        LITL_API static ThreadInfo& get() noexcept;

        /// <summary>
        /// Invoked by the Engine to claim the thread it is instantiated on as the main thread.
        /// </summary>
        LITL_API static void setMainThread() noexcept;

        /// <summary>
        /// Returns if the current thread is the main thread.
        /// </summary>
        /// <returns></returns>
        LITL_API static bool isMainThread() noexcept;
    };

    /// <summary>
    /// A lightweight thread spinner.
    /// It performs a progressive backoff where early spins PAUSE and later spins YIELD.
    /// 
    /// Note: this is not suitable for longer duration waits as it may waste the CPU. 
    /// Depending on the expected worst-case wait duration, then either a binary_semaphore 
    /// or a condition_variable would be better suited mechanisms.
    /// </summary>
    class ThreadSpin
    {
    public:

        /// <summary>
        /// Resets the internal spin count.
        /// Low count level spins are faster than high count spins.
        /// </summary>
        LITL_API void reset();

        /// <summary>
        /// Increments the spin count and stalls the thread. 
        /// 
        /// If count is low it perfroms a CPU-level PAUSE.
        /// If count is high it performs an OS-level YIELD hint.
        /// </summary>
        LITL_API void spin();

    private:

        uint32_t m_count{ 0 };
    };
}

#endif