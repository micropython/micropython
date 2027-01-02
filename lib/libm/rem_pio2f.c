/*
 * This file is part of the MicroPython project, http://micropython.org/
 *
 * The MIT License (MIT)
 *
 * Copyright (c) 2027 Gregory P. Smith
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
 * THE SOFTWARE.
 */

// Argument reduction for sinf(), cosf() and tanf(), by the method of Payne and Hanek, in integer
// arithmetic. fdlibm's routines for this, which use floats, are several times larger. On chips
// without floating point hardware, they are also slower for most angles.
//
// The method: M. H. Payne and R. N. Hanek, "Radian Reduction for Trigonometric Functions", ACM
// SIGNUM Newsletter 18(1), 1983, https://doi.org/10.1145/1057600.1057602

#include <stdint.h>

#include "fdlibm.h"

// The first 224 bits of 2/pi, after 32 zero bits.
static const uint32_t two_over_pi[] = {
    0x00000000, 0xa2f9836e, 0x4e441529, 0xfc2757d1, 0xf534ddc0, 0xdb629599, 0x3c439041, 0xfe5163ab,
};

// 32 bits of 2/pi, starting `shift` bits (0 to 31) into word[0].
static inline uint32_t window(const uint32_t *word, uint32_t shift) {
    return (word[0] << shift) | ((word[1] >> 1) >> (31 - shift));
}

// Find the multiple n of pi/2 that is nearest to x. Put x - n * pi/2 in y[0] + y[1], where y[1]
// is less than the last bit of y[0], and return n modulo 4 (it may be negative).
//
// x must be finite and at least 0.5 in magnitude. The callers handle everything else.
__int32_t __ieee754_rem_pio2f(float x, float *y) {
    uint32_t bits;
    GET_FLOAT_WORD(bits, x);

    #ifdef __FP_FAST_FMAF
    // With a fused multiply-add in hardware, as on Cortex-M4F, this is faster with floats, unless x
    // is very large.
    if ((bits & 0x7fffffff) < 0x46000000) { // |x| < 8192
        // Adding 1.5 * 2**23 to x * 2/pi rounds it to an integer, and leaves that in the low bits.
        // Very close to halfway between two integers, this may pick the other one, which does no
        // harm: the remainder is then at most 0.0004 above pi/4.
        float shifted = __builtin_fmaf(x, 0x1.45f306p-1f, 0x1.8p23f);
        float n = shifted - 0x1.8p23f;
        // Subtract n * pi/2 in three parts. The first step is exact, because it is fused and the
        // difference fits in a float. In the second, n * part is exact, because n has at most 13
        // bits and part has 10.
        float part = -0x1.778p-25f;
        float r = __builtin_fmaf(n, -0x1.921fb6p+0f, x);
        float sum = r - n * part;
        float rest = __builtin_fmaf(n, -0x1.68c234p-39f, (r - sum) - n * part);
        y[0] = sum + rest;
        y[1] = rest - (y[0] - sum);
        GET_FLOAT_WORD(bits, shifted);
        return bits;
    }
    #endif

    // |x| is mantissa * 2**(exponent - 29), with 1 <= mantissa / 2**29 < 2.
    uint32_t mantissa = ((bits << 8) | 0x80000000) >> 2;
    // Only 96 bits of 2/pi matter. Those before them add multiples of 4 to n, and those after
    // them are too small to count.
    uint32_t shift = ((bits >> 23) & 0xff) - 126;
    const uint32_t *word = &two_over_pi[shift / 32];
    shift %= 32;

    // high:low = |x| * 2/pi modulo 4, where 2**62 stands for 1.
    uint64_t product = (((uint64_t)mantissa * window(word + 2, shift)) >> 32) +
        (uint64_t)mantissa * window(word + 1, shift);
    uint32_t high = (uint32_t)(product >> 32) + mantissa * window(word, shift);
    uint32_t low = (uint32_t)product;

    // Split it into the nearest integer n and a fraction from -1/2 to 1/2.
    __int32_t n = (high + 0x20000000) >> 30;
    high -= (uint32_t)n << 30;

    // Collect the sign and exponent of y[0], as they are in a float.
    uint32_t sign_exponent = bits & 0x80000000;
    if (sign_exponent != 0) {
        n = -n;
    }
    if ((int32_t)high < 0) {
        high = ~high;
        low = ~low;
        sign_exponent ^= 0x80000000;
    }

    // Normalize the fraction. No float is so close to a multiple of pi/2 that high is 0. This was
    // checked for every float, and the smallest value is 1, so there are no bits to spare.
    uint32_t zeros = __builtin_clz(high);
    high = (high << zeros) | (low >> (32 - zeros));
    sign_exponent += (128 - zeros) << 23;

    // Multiply by pi/2, and normalize again.
    product = (uint64_t)high * 0xc90fdaa2;
    if ((product >> 63) == 0) {
        product <<= 1;
        sign_exponent -= 1 << 23;
    }

    // Round the top 24 bits to y[0]. The first of them adds 1 to the exponent.
    SET_FLOAT_WORD(y[0], sign_exponent + (((uint32_t)(product >> 39) + 1) >> 1));
    // The next 32 bits, as a signed number, are what the rounding left over.
    float scale;
    SET_FLOAT_WORD(scale, sign_exponent - (54 << 23));
    y[1] = scale * (float)(int32_t)(product >> 8);
    return n;
}
