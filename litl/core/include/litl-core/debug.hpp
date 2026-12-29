#ifndef LITL_CORE_DEBUG_H__
#define LITL_CORE_DEBUG_H__

#include <string>
#include <string_view>

namespace litl
{
    /// <summary>
    /// Debug flag.
    /// </summary>
    inline constexpr bool LITL_DEBUG =
#ifdef NDEBUG
        false;
#else 
        true;
#endif

    template<bool Enabled>
    struct DebugInfoStorage
    {

    };

    /// <summary>
    /// Release build version.
    /// </summary>
    template<>
    struct DebugInfoStorage<false>
    {
        [[nodiscard]] std::string_view getDebugName() const noexcept
        {
            return {};
        }

    protected:

        void setDebugName(std::string_view) noexcept
        {

        }
    };

    /// <summary>
    /// Debug build version.
    /// </summary>
    template<>
    struct DebugInfoStorage<true>
    {
        std::string debugName;

        [[nodiscard]] std::string_view getDebugName() const noexcept
        {
            return debugName;
        }

    protected:

        void setDebugName(std::string_view name)
        {
            debugName = name;
        }
    };

    /// <summary>
    /// Manage debug-only information.
    /// In runtime builds there is zero memory/runtime costs associated with this.
    /// 
    /// Read the name with getDebugName, as the debugName member does not exist in release builds. Guarding it with
    /// `if constexpr (LITL_DEBUG)` is not enough: outside of a template, the discarded branch still has to compile.
    /// </summary>
    class DebugInfo : public DebugInfoStorage<LITL_DEBUG>
    {

    };
}

#endif