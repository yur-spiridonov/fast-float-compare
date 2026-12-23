// fast_compare.hpp
// A fast, branchless alternative to epsilon-based floating point equality
// comparison, based on the ordered-integer property of the IEEE 754 bit
// layout.
//
// SPDX-License-Identifier: MIT
// Author: Iouri Spiridonov

#pragma once

#include <cstdint>
#include <cstring>

namespace fastcmp {

namespace detail {

// ulp_equal_same_sign: the core check, valid ONLY when bits1 and bits2
// have the same sign bit (both >= 0 or both < 0 as signed integers).
// Used internally by areEqual after the sign check. Not exposed directly,
// because calling it on opposite-sign inputs is unsafe (see areEqual's
// documentation for why). For same-sign inputs bits1 - bits2 cannot
// overflow, so its absolute value is the difference of the codes of the
// two numbers.
template <typename Int, typename UInt>
inline bool ulp_equal_same_sign(Int bits1, Int bits2, UInt max_ulps) noexcept
{
    Int diff = bits1 - bits2;
    if (diff < 0) diff = -diff;
    return static_cast<UInt>(diff) <= max_ulps;
}

template <typename Float, typename Int, typename UInt>
inline bool ulp_equal(Float a, Float b, UInt max_ulps) noexcept
{
    Int bits1, bits2;
    std::memcpy(&bits1, &a, sizeof(Float));
    std::memcpy(&bits2, &b, sizeof(Float));

    // Sign bit is the top bit: negative when interpreted as signed Int.
    bool neg1 = bits1 < 0;
    bool neg2 = bits2 < 0;

    if (neg1 != neg2)
    {
        // Different signs: NEVER equal, including +0.0 vs -0.0.
        //
        // This branch is NOT optional: without it, bits1 - bits2 for x
        // and -x of equal magnitude is exactly +-2^(bitwidth-1), which
        // overflows the signed integer and wraps to the most negative
        // representable value -- which then passes "<= 1". areEqual(x,-x)
        // would incorrectly return true for EVERY nonzero x, not just
        // values near denorm_min().
        return false;
    }

    return ulp_equal_same_sign<Int, UInt>(bits1, bits2, max_ulps);
}

} // namespace detail

// ---------------------------------------------------------------------
// areEqual
//
// Compares two floating point numbers by their codes: the IEEE 754 bit
// patterns read as signed integers. The numbers are equal if the
// difference of their codes does not exceed max_ulps (1 by default).
// For numbers of the same scale this difference is measured in ULP_K,
// one unit in the last place of the integer coefficient K.
//
// THE ALGORITHM, IN TWO STEPS:
//   1. Different signs -> unequal. ALWAYS, including +0.0 vs -0.0. A
//      positive number and a negative number are simply never equal.
//   2. Same sign -> |bits1 - bits2| <= max_ulps.
//
// Step 1 is NOT an optional safety check -- it is part of the correct
// algorithm: for ANY nonzero x, areEqual(x, -x) would otherwise
// incorrectly return true, because bits(x) - bits(-x) is exactly
// +-2^(bitwidth-1), which overflows the signed integer type and wraps
// around to a value that passes "<= 1".
//
// WHY 1 ULP_K: two binary numbers are compared, nothing else is known
// about them. Adjacent values are the closest two distinct numbers the
// format can represent. The threshold means: if the difference of the
// codes does not exceed it, the numbers are equal, otherwise they are
// different. 1 ULP_K is the only threshold that follows from the format
// itself: within it the rounding intervals of the two numbers coincide
// or touch.
//
// max_ulps: any other threshold comes from outside considerations (for
// example, a preliminary (or assumed) error estimate of the computation
// that produced the numbers) and is a parameter of the call, not part of
// the algorithm. The function knows nothing about the history of the
// numbers. The programmer decides which difference of codes to accept.
// 0 means the compared numbers are exactly equal.
//
// PRECONDITION: neither `a` nor `b` is NaN.
// ---------------------------------------------------------------------

inline bool areEqual(double a, double b, uint64_t max_ulps = 1) noexcept
{
    return detail::ulp_equal<double, int64_t, uint64_t>(a, b, max_ulps);
}

inline bool areEqual(float a, float b, uint32_t max_ulps = 1) noexcept
{
    return detail::ulp_equal<float, int32_t, uint32_t>(a, b, max_ulps);
}

} // namespace fastcmp
