// Arithmetic on the 64-bit numbers of a game file's rules that stops at the range's ends instead
// of wrapping around, so a score past the largest number stays at the largest number. A division
// and a remainder by 0 give 0.
#pragma once
#include <stdint.h>

/// Gets @p a plus @p b, held to the range of a 64-bit number.
inline int64_t saturatingAdd(int64_t a, int64_t b) {
    int64_t r = 0;
    if (__builtin_add_overflow(a, b, &r)) {
        return b > 0 ? INT64_MAX : INT64_MIN;
    }
    return r;
}

/// Gets @p a minus @p b, held to the range of a 64-bit number.
inline int64_t saturatingSubtract(int64_t a, int64_t b) {
    int64_t r = 0;
    if (__builtin_sub_overflow(a, b, &r)) {
        return b < 0 ? INT64_MAX : INT64_MIN;
    }
    return r;
}

/// Gets @p a times @p b, held to the range of a 64-bit number.
inline int64_t saturatingMultiply(int64_t a, int64_t b) {
    int64_t r = 0;
    if (__builtin_mul_overflow(a, b, &r)) {
        return (a < 0) != (b < 0) ? INT64_MIN : INT64_MAX;
    }
    return r;
}

/// Gets @p a divided by @p b, rounded toward 0. A division by 0 gives 0.
inline int64_t saturatingDivide(int64_t a, int64_t b) {
    if (b == 0) {
        return 0;
    }
    // The one quotient past the range: the smallest number divided by -1.
    if (a == INT64_MIN && b == -1) {
        return INT64_MAX;
    }
    return a / b;
}

/// Gets the remainder of @p a divided by @p b, with the sign of @p a. A remainder by 0 gives 0.
inline int64_t saturatingRemainder(int64_t a, int64_t b) {
    // A remainder by -1 is always 0, and taking it of the smallest number would trap.
    if (b == 0 || b == -1) {
        return 0;
    }
    return a % b;
}

/// Gets -@p a, held to the range of a 64-bit number.
inline int64_t saturatingNegate(int64_t a) {
    return a == INT64_MIN ? INT64_MAX : -a;
}
