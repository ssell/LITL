#include <atomic>
#include <chrono>
#include <filesystem>
#include <thread>

#include "tests.hpp"
#include "litl-core/task.hpp"
#include "litl-core/thread.hpp"

namespace litl::tests
{
    namespace
    {
        TaskThreadPool& GetTestTaskThreadPool() noexcept
        {
            static TaskThreadPool threadPool(1u);
            return threadPool;
        }

        static ThreadInfo workerThreadInfo{};

        /// <summary>
        /// Retrieves the file size from a worker thread and then hops back to the main/calling thread and returns the value.
        /// </summary>
        Task<size_t> testLoadFileSize(std::string path)
        {
            co_yield 1337ull;                                               // Yield and store 1337 as the current Task value.
            co_await ResumeTaskOnWorkerThread{ GetTestTaskThreadPool() };   // Go from the main thread to the worker thread.

            workerThreadInfo = ThreadInfo::get();
            size_t size = static_cast<size_t>(std::filesystem::file_size(path));

            co_await ResumeTaskOnMainThread{};                              // Go from the worker thread back to the main thread.
            co_return size;                                                 // Signal completion and store the file size in the current Task value.
        }
    }

    // -------------------------------------------------------------------------------------
    // Tests
    // -------------------------------------------------------------------------------------

    LITL_TEST_CASE("Task Run", "[core::tasks]")
    {
        TaskThreadQueue::RegisterMainThreadQueue();                                     // Normally called by the engine, but need to do it ourselves in tests.
        const auto originalThread = ThreadInfo::get();
        
        {
            // Create our Task. Note it does not run until it is directed to (either via a co_await or resume).
            Task<size_t> loadFileSizeTask = testLoadFileSize("litl-tests.exe");
            TaskStatus<size_t> taskResult{};

            // Normally the Task would process automatically by the Engine since it drains the main thread TaskThreadQueue.
            // However, we do not have that behavior in the test suite. So we need to manually execute the Task and then
            // keep calling drain on the main thread queue until the Task is done.
            auto syncWaitCoroutine = SyncWaitCoroutine::run(loadFileSizeTask, taskResult);

            syncWaitCoroutine.handle.resume();                                          // Start running our task via the syncWaitCoroutine to the first co_yield.
                                                                                        // It is still on the main thread so it will run until the co_yield and then the flow returns back here.
            REQUIRE(loadFileSizeTask.value().status == TaskStatusType::Running);        // When coroutine starts the status is set to Running.
            REQUIRE(loadFileSizeTask.value().state == TaskExecutionState::Yielded);     // At the first co_yield, the coroutine returns 1337u and so that value is stored.
            REQUIRE(loadFileSizeTask.value().value == 1337ull);
            
            syncWaitCoroutine.handle.resume();                                          // Run from co_yield to the co_await.
            
            while (!syncWaitCoroutine.handle.done())                                    // The coroutine will now move to the worker thread, perform file size calculation, and then eventually move back to the main thread.
            {
                TaskThreadQueue::GetMainThreadQueue().drain();
            }

            // At this point the coroutine has returned back to the main thread and then signalled itself complete via its co_return.

            // Make sure the task completed successfully with a non-zero file size.
            REQUIRE(loadFileSizeTask.value().status == TaskStatusType::Complete);
            REQUIRE(loadFileSizeTask.value().state == TaskExecutionState::Returned);
            REQUIRE(loadFileSizeTask.value().value.has_value());
            REQUIRE(loadFileSizeTask.value().value > 1337ull);
            REQUIRE(taskResult.value.has_value());
            REQUIRE(taskResult.value.value() > 1337ull);
        }

        // Make sure the task performed work on a separate worker thread and returned back to the main thread upon completion.
        const auto resolvingThread = ThreadInfo::get();
        const auto workerThread = workerThreadInfo;

        REQUIRE(originalThread.index == resolvingThread.index);
        REQUIRE(originalThread.index != workerThread.index);
    } LITL_END_TEST_CASE

    LITL_TEST_CASE("Task Thread Pool Shutdown", "[core::tasks]")
    {
        // The pool used to destroy its condition variable while the workers were still waiting on it, which could hang.
        // So if this test never finishes, that is what broke.

        for (auto i = 0; i < 20; ++i)
        {
            TaskThreadPool idlePool(4u);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));      // give the workers a chance to start waiting
        }

        // Work that is still queued when the pool is destroyed is completed first.
        std::atomic<uint32_t> completed{ 0u };

        {
            TaskThreadPool busyPool(2u);

            for (auto i = 0u; i < 100u; ++i)
            {
                busyPool.post([&completed]() -> void { completed.fetch_add(1u); });
            }
        }

        REQUIRE(completed.load() == 100u);
    } LITL_END_TEST_CASE
}