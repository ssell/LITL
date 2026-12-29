#ifndef LITL_CORE_TASK_THREAD_POOL_H__
#define LITL_CORE_TASK_THREAD_POOL_H__

#include <condition_variable>
#include <coroutine>
#include <cstdint>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

#include "litl-core/api.hpp"
#include "litl-core/moveOnlyFunc.hpp"

namespace litl
{
    /// <summary>
    /// A pool of worker threads that process tasks.
    /// Primarily used in conjunction with the ResumeTaskOnThreadPool utility.
    /// </summary>
    class TaskThreadPool final
    {
    public:

        LITL_API explicit TaskThreadPool(uint32_t threadCount);

        /// <summary>
        /// Blocks until the workers have finished all work that is still in the queue.
        /// </summary>
        ~TaskThreadPool() = default;

        /// <summary>
        /// Adds the coroutine to the queue of work to be run.
        /// </summary>
        /// <param name="handle"></param>
        LITL_API void schedule(std::coroutine_handle<> handle) noexcept;

        /// <summary>
        /// Adds a custom function to the queue of work to be run.
        /// </summary>
        /// <param name="func"></param>
        LITL_API void post(MoveOnlyFunc<void()> func) noexcept;

    private:

        /// <summary>
        /// Each worker thread waits for a work item to become available and then processes it.
        /// </summary>
        /// <param name="stop"></param>
        void workerLoop(std::stop_token stop) noexcept;

        std::mutex m_mutex;
        std::condition_variable_any m_conditionVariable;
        std::deque<MoveOnlyFunc<void()>> m_queue;

        // Must be the last member. Members are destroyed in reverse order, so this stops and joins the
        // workers (via ~jthread) while the mutex, condition variable, and queue they use still exist.
        std::vector<std::jthread> m_workers;
    };
}

#endif