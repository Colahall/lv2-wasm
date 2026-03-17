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
 * @file lv2_wasm32_lib.c
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @date 2026-03-13
 */

#include "lv2_wasm32.h"
#include "lv2_wasm32_utils.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

#include <stdio.h>

#ifdef LOG
#  define LOG_MODULE_NAME "plugin-wasm23-lib"
#endif

/**
 * @brief Allocates aligned memory within the WebAssembly environment.
 *
 * This function wraps the standard `aligned_alloc` and is exported to the
 * host. It allows the host environment to allocate memory with specific
 * alignment requirements directly inside the WASM linear memory space.
 *
 * @param[in] alignment The alignment requirement in bytes. Must be a power of
 *                      two and a multiple of `sizeof(void*)`.
 *
 * @param[in] size      The number of bytes to allocate. Should be a multiple
 *                      of the alignment.
 *
 * @return void*        A pointer to the allocated memory inside the WASM
 *                      sandbox, or NULL if the allocation fails.
 */
void*
WASM_EXPORT(lv2_wasm32_aligned_alloc)(size_t alignment, size_t size)
{
  LOG("alignment = %zu, size = %zu", alignment, size);
  return aligned_alloc(alignment, size);
}

/**
 * @brief Allocates standard memory within the WebAssembly environment.
 *
 * This function wraps the standard `malloc` and is exported to allow the host
 * to dynamically allocate unaligned memory blocks inside the WASM sandbox.
 * This is crucial for passing dynamically sized data into the plugin.
 *
 * @param[in] size  The number of bytes to allocate.
 *
 * @return void*    A pointer to the allocated memory inside the WASM sandbox,
 *                  or NULL if the allocation fails.
 */
void*
WASM_EXPORT(lv2_wasm32_alloc)(size_t size)
{
  LOG("size = %zu", size);
  return malloc(size);
}

/**
 * @brief Frees previously allocated memory within the WebAssembly environment.
 *
 * This function wraps the standard `free` and is exported so the host can
 * release memory it previously allocated via `lv2_wasm32_alloc` or
 * `lv2_wasm32_aligned_alloc` back to the WASM heap. This prevents memory leaks
 * inside the virtual machine.
 *
 * @param[in] ptr   A pointer to the memory block to be freed. If ptr is NULL,
 *                  no operation is performed.
 */
void
WASM_EXPORT(lv2_wasm32_free)(void* ptr)
{
  LOG("ptr = %p", ptr);
  free(ptr);
}
