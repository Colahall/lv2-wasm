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
 * @file plugin.c
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @date 2026-03-17
 */

#include <lv2.h>

// Needs to be included after lv2.h to avoid redefinition of LV2_SYMBOL_EXPORT
#include "lv2_wasm32.h"

#include "lv2_wasm32_utils.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>

#include <stdio.h>

#define PLUGIN_URI "http://example.com/plugin"

#ifdef LOG
#  define LOG_MODULE_NAME "plugin"
#endif

enum { PLUGIN_INPUT = 0, PLUGIN_OUTPUT = 1 };

typedef struct {
  float* input;
  float* output;
} Test;

static LV2_Handle
instantiate(const LV2_Descriptor*     descriptor,
            double                    rate,
            const char*               path,
            const LV2_Feature* const* features)
{
  LOG("descriptor %p, rate %f, path %s, feature %p",
      descriptor,
      rate,
      path,
      features);

  Test* test = calloc(1, sizeof(Test));
  return (LV2_Handle)test;
}

static void
activate(LV2_Handle instance)
{
  LOG("instance %p", instance);
}

static void
connect_port(LV2_Handle instance, uint32_t port, void* data)
{
  LOG("port %u to %p", port, data);

  Test* test = (Test*)instance;
  if (test) {
    switch (port) {
    case PLUGIN_INPUT:
      test->input = (float*)data;
      break;
    case PLUGIN_OUTPUT:
      test->output = (float*)data;
      break;
    default:
      break;
    }
  }
}

static void
run(LV2_Handle instance, uint32_t sample_count)
{
  LOG("instance %p, sample count %u", instance, sample_count);

  Test* test = (Test*)instance;
  for (uint32_t i = 0; i < sample_count; ++i) {
    test->output[i] = test->input[i];
  }
}

static void
cleanup(LV2_Handle instance)
{
  LOG("instance %p", instance);
  free(instance);
}

static void
deactivate(LV2_Handle instance)
{
  LOG("instance %p", instance);
}

static const LV2_Descriptor descriptor = {
  PLUGIN_URI,   // URI
  instantiate,  // instantiate function
  connect_port, // connect port function
  activate,     // activate function
  run,          // run function
  deactivate,   // deactivate function
  cleanup,      // cleanup function
  NULL          // extension_data
};

LV2_SYMBOL_EXPORT
const LV2_Descriptor*
lv2_descriptor(uint32_t index)
{
  switch (index) {
  case 0:
    LOG("index %u, returning descriptor", index);
    return &descriptor;
  default:
    LOG("index %u, returning NULL", index);
    return NULL;
  }
}
