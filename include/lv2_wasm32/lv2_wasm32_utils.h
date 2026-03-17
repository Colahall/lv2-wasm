/*
 * MIT License
 *
 * Copyright (c) 2026 Colahall, LLC <https://colahall.io>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 */

/**
 * @file lv2_wasm32_utils.h
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @date 2026-03-14
 */

#ifndef LV2_WASM32_UTILS_H_
#define LV2_WASM32_UTILS_H_

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

static inline bool
is_pow2(uint32_t z)
{
  return (z > 0) && ((z & (z - 1U)) == 0);
}

static inline uint32_t
next_pow2(uint32_t z)
{
  if (z <= UINT32_C(2)) {
    return UINT32_C(2);
  } else if (is_pow2(z)) {
    return z;
  } else {
#if defined(__GNUC__) || defined(__clang__)
    uint32_t lg2 = UINT32_C(31) - __builtin_clz(z);
#elif defined(_MSC_VER)
    uint32_t lg2 = uint32_t(31) - __lzcnt64(z);
#else
    uint32_t lg2 = 0;
    for (uint32_t t = z; t > 1; t >>= 1) {
      lg2++;
    }
#endif
    return UINT32_C(1) << (lg2 + 1);
  }
}

#define LOG(...)                                          \
  do {                                                    \
    printf("== [%s]: %s == ", LOG_MODULE_NAME, __func__); \
    printf(__VA_ARGS__);                                  \
    printf("\n");                                         \
  } while (0)

#endif // LV2_WASM32_UTILS_H_
