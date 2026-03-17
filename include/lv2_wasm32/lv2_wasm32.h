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
 * @file lv2_wasm32.h
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @date 2026-03-13
 */

#ifndef LV2_WASM32_H_
#define LV2_WASM32_H_

#ifdef __wasm32__
#  define WASM_EXPORT(NAME)                                      \
    __attribute__((used)) __attribute__((visibility("default"))) \
    __attribute__((export_name(#NAME))) NAME
#else
#  define WASM_EXPORT(NAME) NAME
#endif /* __wasm32__ */

#ifdef __wasm32__
#  ifdef LV2_SYMBOL_EXPORT
#    undef LV2_SYMBOL_EXPORT
#    define LV2_SYMBOL_EXPORT __attribute__((export_name("lv2_descriptor")))
#  endif /* LV2_SYMBOL_EXPORT */
#endif   /* __wasm32__ */

#endif /* LV2_WASM32_H_ */