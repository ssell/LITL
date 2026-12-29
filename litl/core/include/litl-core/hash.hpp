#ifndef LITL_CORE_HASH_H__
#define LITL_CORE_HASH_H__

#include <cassert>
#include <cstdint>
#include <span>
#include <string_view>
#include <type_traits>

#include "litl-core/api.hpp"

namespace litl
{
    LITL_API uint32_t hash32(void const* data, size_t length);
    LITL_API uint32_t hash32(void const* data, size_t length, uint32_t seed);

    LITL_API uint64_t hash64(void const* data, size_t length);
    LITL_API uint64_t hash64(void const* data, size_t length, uint64_t seed);

    LITL_API void hashCombine32(uint32_t& lhs, uint32_t rhs);
    LITL_API void hashCombine64(uint64_t& lhs, uint64_t rhs);
    
    template<typename T>
    uint64_t hashPOD(T const& pod)
    {
        static_assert(std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>);
        return hash64(&pod, sizeof(T));
    }

    template<typename T>
    uint64_t hashPOD(T const& pod, uint64_t seed)
    {
        static_assert(std::is_trivially_copyable_v<T> && std::is_standard_layout_v<T>);
        return hash64(&pod, sizeof(T), seed);
    }

    template<typename T>
    uint64_t hashArray(std::span<T const> data)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        return hash64(data.data(), data.size_bytes());
    }

    template<typename T>
    uint64_t hashArray(std::span<T const> data, uint64_t seed)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        return hash64(data.data(), data.size_bytes(), seed);
    }

    template<typename T>
    uint64_t hashSubarray(std::span<T const> data, size_t start, size_t length)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        assert((start + length) <= data.size());
        return hash64(data.data() + start, sizeof(T) * length);
    }

    template<typename T>
    uint64_t hashSubarray(std::span<T const> data, size_t start, size_t length, uint64_t seed)
    {
        static_assert(std::is_trivially_copyable_v<T>);
        assert((start + length) <= data.size());
        return hash64(data.data() + start, sizeof(T) * length, seed);
    }

    LITL_API uint64_t hashString(std::string_view str);
    LITL_API uint64_t hashString(std::string_view str, uint64_t seed);

    constexpr uint64_t fastHashString(std::string_view str)
    {
        // Hashes using FNV-1A instead of xxHash.
        // xxHash has better statistical quality and is better suited for large data sets, but FNV-1A is faster.

        uint64_t h = 1469598103934665603ull;        // offset basis

        for (char c : str)
        {
            h ^= static_cast<std::uint8_t>(c);
            h *= 1099511628211ull;                  // prime
        }

        return h;
    }
}

#endif