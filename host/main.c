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

#include "lv2_wasm32_host.h"

#include <stdio.h>

int
main()
{
  // Create a new plugin instance
  LV2_WASM32_Port_Info port_classes[] = {
    PORT_AUDIO | PORT_INPUT,
    PORT_AUDIO | PORT_OUTPUT,
  };

  LV2_WASM32_Plugin* plugin =
    lv2_wasm32_plugin_create("plugin.lv2/plugin.wasm", port_classes, 2, 1024);

  if (!plugin) {
    fprintf(stderr, "failed to create plugin instance\n");
    return 1;
  }

  // The plugin is now instantiated and ready to be activated and run
  printf("Plugin successfully loaded and instantiated!\n");

  // Call instantiate to initialize the plugin's internal state
  if (lv2_wasm32_plugin_instantiate(plugin, 48000.0, "bundle_path", NULL)) {
    fprintf(stderr, "failed to instantiate plugin\n");
    goto fail;
  }

  // Call port connection for input and output ports
  float input_buffer[4]  = {0.0f, 0.1f, 0.2f, 0.3f};
  float output_buffer[4] = {0.0f};

  if (lv2_wasm32_plugin_connect_port(plugin, 0, input_buffer)) {
    fprintf(stderr, "failed to connect input port (index 0)\n");
    goto fail;
  }

  if (lv2_wasm32_plugin_connect_port(plugin, 1, output_buffer)) {
    fprintf(stderr, "failed to connect output port (index 1)\n");
    goto fail;
  }

  // Activate the plugin
  if (lv2_wasm32_plugin_activate(plugin)) {
    fprintf(stderr, "failed to activate plugin\n");
    goto fail;
  }

  // Call the process function with input and output
  if (lv2_wasm32_plugin_run(plugin, 4)) {
    fprintf(stderr, "failed to run plugin\n");
    goto fail;
  }

  // Print the input and output buffers to verify processing
  for (size_t i = 0; i < 4; ++i) {
    printf("input_buffer[%zu] = %f, output_buffer[%zu] = %f\n",
           i,
           input_buffer[i],
           i,
           output_buffer[i]);
  }

  // Call the deactivate
  if (lv2_wasm32_plugin_deactivate(plugin)) {
    fprintf(stderr, "failed to deactivate plugin\n");
    goto fail;
  }

  // Call cleanup before exiting
  if (lv2_wasm32_plugin_cleanup(plugin)) {
    fprintf(stderr, "failed to cleanup plugin\n");
    goto fail;
  }

  lv2_wasm32_plugin_destroy(plugin);
  return 0;

fail:
  lv2_wasm32_plugin_destroy(plugin);
  return 1;
}