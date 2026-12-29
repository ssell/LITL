#ifndef LITL_CORE_MATH_COMMON_H__
#define LITL_CORE_MATH_COMMON_H__

#include <algorithm>
#include <assert.h>
#include <bit>
#include <cmath>
#include <span>

#include "litl-core/api.hpp"
#include "litl-core/constants.hpp"

namespace litl
{
    [[nodiscard]] constexpr float clamp(float value, float min, float max) noexcept
    {
        assert(min <= max);
        return std::clamp(value, min, max);
    }

    [[nodiscard]] constexpr double clamp(double value, double min, double max) noexcept
    {
        assert(min <= max);
        return std::clamp(value, min, max);
    }

    [[nodiscard]] constexpr uint32_t clamp(int32_t value, int32_t min, int32_t max) noexcept
    {
        assert(min <= max);
        return std::clamp(value, min, max);
    }

    [[nodiscard]] constexpr uint32_t clamp(uint32_t value, uint32_t min, uint32_t max) noexcept
    {
        assert(min <= max);
        return std::clamp(value, min, max);
    }

    [[nodiscard]] constexpr float (min)(float a, float b) noexcept
    {
        return (std::min)(a, b);
    }

    [[nodiscard]] constexpr double (min)(double a, double b) noexcept
    {
        return (std::min)(a, b);
    }

    [[nodiscard]] constexpr uint32_t(min)(int32_t a, int32_t b) noexcept
    {
        return (std::min)(a, b);
    }

    [[nodiscard]] constexpr uint32_t(min)(uint32_t a, uint32_t b) noexcept
    {
        return (std::min)(a, b);
    }

    [[nodiscard]] constexpr uint64_t(min)(uint64_t a, uint64_t b) noexcept
    {
        return (std::min)(a, b);
    }

    [[nodiscard]] constexpr float (max)(float a, float b) noexcept
    {
        return (std::max)(a, b);
    }

    [[nodiscard]] constexpr double (max)(double a, double b) noexcept
    {
        return (std::max)(a, b);
    }

    [[nodiscard]] constexpr uint32_t(max)(int32_t a, int32_t b) noexcept
    {
        return (std::max)(a, b);
    }

    [[nodiscard]] constexpr uint32_t(max)(uint32_t a, uint32_t b) noexcept
    {
        return (std::max)(a, b);
    }

    [[nodiscard]] constexpr uint64_t(max)(uint64_t a, uint64_t b) noexcept
    {
        return (std::max)(a, b);
    }

    [[nodiscard]] constexpr bool fequals(float a, float b, float relEpsilon = constants::relative_epsilon, float epsilon = constants::epsilon) noexcept
    {
        // Note we use both an epsilon and relative epsilon value.
        // Absolute epsilon by itself can fail for large numbers where the gap between representable floats is greater than epsilon itself.
        // For larger values, relative epsilon is used to scale the comparison to the magnitude of the values.
        float diff = abs(a - b);

        if (diff <= epsilon)
        {
            return true;
        }

        return diff <= relEpsilon * (max)(abs(a), abs(b));
    }

    [[nodiscard]] constexpr bool fequals(double a, double b, double relEpsilon = constants::relative_epsilon_d, double epsilon = constants::epsilon_d) noexcept
    {
        // Note we use both an epsilon and relative epsilon value.
        // Absolute epsilon by itself can fail for large numbers where the gap between representable floats is greater than epsilon itself.
        // For larger values, relative epsilon is used to scale the comparison to the magnitude of the values.
        float diff = abs(a - b);

        if (diff <= epsilon)
        {
            return true;
        }

        return diff <= relEpsilon * (max)(abs(a), abs(b));
    }

    [[nodiscard]] constexpr bool allEquals(std::span<float const> values, float check, float relEpsilon = constants::relative_epsilon, float epsilon = constants::epsilon) noexcept
    {
        bool all = true;

        for (float v : values)
        {
            all = all && fequals(v, check, relEpsilon, epsilon);
        }

        return all;
    }

    [[nodiscard]] constexpr bool isZero(float x, float epsilon = constants::epsilon) noexcept
    {
        if (std::isnan(x)) { return false; }
        if (!std::isfinite(x)) { return false; }
        return ((x < epsilon) && (x > -epsilon));
    }

    [[nodiscard]] constexpr bool isZero(double x, double epsilon = constants::epsilon_d) noexcept
    {
        if (std::isnan(x)) { return false; }
        if (!std::isfinite(x)) { return false; }
        return ((x < epsilon) && (x > -epsilon));
    }

    [[nodiscard]] constexpr bool isZero(int32_t x) noexcept
    {
        if (!std::isfinite(x)) { return false; }
        return x == 0;
    }

    [[nodiscard]] constexpr bool isZero(uint32_t x) noexcept
    {
        if (!std::isfinite(x)) { return false; }
        return x == 0;
    }

    [[nodiscard]] constexpr bool anyZero(std::span<float const> values) noexcept
    {
        bool any = false;

        for (float v : values)
        {
            any = any || isZero(v);
        }

        return any;
    }

    [[nodiscard]] constexpr bool anyZero(float const* values, uint32_t count) noexcept
    {
        assert(values != nullptr);
        return anyZero(std::span{ values, count });
    }

    [[nodiscard]] constexpr bool isOne(float x, float relEpsilon = constants::relative_epsilon, float epsilon = constants::epsilon) noexcept
    {
        if (std::isnan(x)) { return false; }
        if (!std::isfinite(x)) { return false; }
        return (std::abs(x - 1.0f) < epsilon);
    }

    [[nodiscard]] constexpr bool isOne(double x, double relEpsilon = constants::relative_epsilon_d, double epsilon = constants::epsilon_d) noexcept
    {
        if (std::isnan(x)) { return false; }
        if (!std::isfinite(x)) { return false; }
        return (std::abs(x - 1.0) < epsilon);
    }

    [[nodiscard]] constexpr bool isOne(int32_t x) noexcept
    {
        if (!std::isfinite(x)) { return false; }
        return x == 1;
    }

    [[nodiscard]] constexpr bool isOne(uint32_t x) noexcept
    {
        if (!std::isfinite(x)) { return false; }
        return x == 1;
    }

    [[nodiscard]] constexpr bool between(float x, float a, float b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool between(double x, double a, double b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool between(int32_t x, int32_t a, int32_t b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool between(uint32_t x, uint32_t a, uint32_t b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool between(int64_t x, int64_t a, int64_t b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool between(uint64_t x, uint64_t a, uint64_t b, bool inclusive = true) noexcept
    {
        assert(a < b);
        return (inclusive ? (x >= a) && (x <= b) : (x > a) && (x < b));
    }

    [[nodiscard]] constexpr bool overlap(uint32_t astart, uint32_t aend, uint32_t bstart, uint32_t bend) noexcept
    {
        return between(astart, bstart, bend) || between(aend, bstart, bend);
    }


    [[nodiscard]] constexpr float abs(float x) noexcept
    {
        return std::fabs(x);
    }

    [[nodiscard]] constexpr double abs(double x) noexcept
    {
        return std::fabs(x);
    }

    [[nodiscard]] constexpr uint32_t abs(int32_t x) noexcept
    {
        return std::abs(x);
    }

    [[nodiscard]] constexpr uint32_t abs(uint32_t x) noexcept
    {
        return x;
    }

    // std::pow(f) is not constexpr, so ours is not either
    [[nodiscard]] LITL_API float powf(float base, float exponent) noexcept;
    [[nodiscard]] LITL_API float powf(float base, int32_t exponent) noexcept;
    [[nodiscard]] LITL_API float powf(float base, uint32_t exponent) noexcept;
    [[nodiscard]] LITL_API double powd(double base, double exponent) noexcept;
    [[nodiscard]] LITL_API double powd(double base, int32_t exponent) noexcept;
    [[nodiscard]] LITL_API double powd(double base, uint32_t exponent) noexcept;
    [[nodiscard]] LITL_API uint32_t pow(uint32_t base, uint32_t exponent) noexcept;
    [[nodiscard]] LITL_API uint32_t pow(uint32_t base, int32_t exponent) noexcept;
    [[nodiscard]] LITL_API int32_t pow(int32_t base, int32_t exponent) noexcept;
    [[nodiscard]] LITL_API int32_t pow(int32_t base, uint32_t exponent) noexcept;

    [[nodiscard]] constexpr float lerp(float a, float b, float t) noexcept
    {
        return std::lerp(a, b, t);
    }

    [[nodiscard]] constexpr double lerp(double a, double b, double t) noexcept
    {
        return std::lerp(a, b, t);
    }

    [[nodiscard]] constexpr float degreesToRadians(float deg) noexcept
    {
        return (deg * constants::deg_to_rad);
    }

    [[nodiscard]] constexpr double degreesToRadians(double deg) noexcept
    {
        return (deg * constants::deg_to_rad_d);
    }

    [[nodiscard]] constexpr float radiansToDegrees(float rad) noexcept
    {
        return (rad * constants::rad_to_deg);
    }

    [[nodiscard]] constexpr double radiansToDegrees(double const rad) noexcept
    {
        return (rad * constants::rad_to_deg_d);
    }

    [[nodiscard]] constexpr uint32_t isPow2(int32_t x) noexcept
    {
        return (x > 0) && ((x & (x - 1)) == 0);
    }

    [[nodiscard]] constexpr uint32_t isPow2(uint32_t x) noexcept
    {
        return (x > 0) && ((x & (x - 1)) == 0);
    }

    /// <summary>
    /// Calculates the smallest integral power of two that is not smaller than x.
    /// </summary>
    /// <param name="x"></param>
    /// <returns></returns>
    [[nodiscard]] constexpr uint32_t roundUpToPow2(uint32_t x) noexcept
    {
        // ezpz
        return std::bit_ceil(x);
    }

    [[nodiscard]] constexpr size_t alignMemoryOffsetUp(size_t offset, size_t alignment) noexcept
    {
        /**
         * Example: offset = 13, alignment = 8. returns 16
         *
         *     (offset + alignment - 1) = 20 = 0001 0100
         *     (alignment - 1) = 7 = 0000 0111, but we NOT it so ~7 = 1111 1000
         *
         * Bitwise operation:
         *
         *     0001 0100
         *   & 1111 1000
         *   -----------
         *     0001 0000 = 16
         */

        assert(alignment > 0);
        assert((alignment & (alignment - 1)) == 0);     // power of 2
        // ^ note this will trigger if we ever add support for RGB32_SFloat or similar sized formats. Those however are not sampleable, so not sure why we would ...

        return (offset + alignment - 1) & ~(alignment - 1);
    }

    /// <summary>
    /// Returns the fractional part of a floating point value.
    /// </summary>
    [[nodiscard]] constexpr float fract(float x) noexcept
    {
        float intPart;
        return std::modf(x, &intPart);
    }

    [[nodiscard]] constexpr float (sin)(float x) noexcept
    {
        return std::sin(x);
    }

    [[nodiscard]] constexpr float (cos)(float x) noexcept
    {
        return std::cos(x);
    }
}

#endif