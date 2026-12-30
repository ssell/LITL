#include "tests.hpp"
#include "litl-ecs/system/systemTraits.hpp"

namespace litl::tests
{
    // -------------------------------------------------------------------------------------
    // System Execution Policy Static Tests
    // -------------------------------------------------------------------------------------

    struct SystemWithoutExecutionPolicy {};
    struct SystemWithExclusiveExecutionPolicy { static constexpr SystemExecutionPolicy ExecutionPolicy = SystemExecutionPolicy::Exclusive; };
    struct SystemWithParallelExecutionPolicy { static constexpr SystemExecutionPolicy ExecutionPolicy = SystemExecutionPolicy::Parallel; };

    struct SystemInEditMode { static constexpr bool RunsInEditMode = true; };
    struct SystemNotInEditMode { static constexpr bool RunsInEditMode = false; };

    static_assert(!HasSystemExecutionOverride<SystemWithoutExecutionPolicy>);
    static_assert(HasSystemExecutionOverride<SystemWithExclusiveExecutionPolicy>);
    static_assert(HasSystemExecutionOverride<SystemWithParallelExecutionPolicy>);

    static_assert(GetSystemExecutionPolicy<SystemWithoutExecutionPolicy> == SystemExecutionPolicy::Parallel);
    static_assert(GetSystemExecutionPolicy<SystemWithExclusiveExecutionPolicy> == SystemExecutionPolicy::Exclusive);
    static_assert(GetSystemExecutionPolicy<SystemWithParallelExecutionPolicy> == SystemExecutionPolicy::Parallel);

    // Systems are gameplay unless they say otherwise.
    static_assert(!GetSystemRunsInEditMode<SystemWithoutExecutionPolicy>);
    static_assert(!GetSystemRunsInEditMode<SystemNotInEditMode>);
    static_assert(GetSystemRunsInEditMode<SystemInEditMode>);
}