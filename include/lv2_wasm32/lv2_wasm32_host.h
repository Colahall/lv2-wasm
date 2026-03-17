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
 * @file lv2_wasm32_host.h
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @brief Host functions for LV2 WASM
 * @date 2026-03-14
 */

#ifndef LV2_WASM32_HOST_H_
#define LV2_WASM32_HOST_H_

#include <lv2.h>

#include <stddef.h>
#include <stdint.h>

/**
 * @brief Maps a native host memory pointer to a Wasm virtual memory offset.
 */
typedef struct {
  void*    host_ptr; /**< Pointer to the host's native audio/control buffer */
  uint32_t guest_offset; /**< Byte offset inside the Wasm guest linear memory */
  uint32_t
    port_class; /**< Bitwise combination of LV2_WASM32_Port_Class flags */
} LV2_WASM32_Port_Map;

/**
 * @brief Represents an instantiated Wasm-backed LV2 plugin.
 */
typedef struct LV2_WASM32_Plugin LV2_WASM32_Plugin;

/**
 * @brief Temporary structure for parsed LV2 port type information.
 */
typedef struct {
  uint32_t
    port_class; /**< Bitwise combination of LV2_WASM32_Port_Class flags */
} LV2_WASM32_Port_Info;

/**
 * @brief Error codes for the LV2 WASM32 host operations.
 */
enum LV2_WASM32_Error {
  LV2_WASM32_SUCCESS = 0,
  LV2_WASM32_ERR_ALLOCATION,
  LV2_WASM32_ERR_INVALID_ARGUMENT,
  LV2_WASM32_ERR_INVALID_PORT_INDEX,
  LV2_WASM32_ERR_BAD_STATE,
  LV2_WASM32_ERR_MISSING_EXPORT,
  LV2_WASM32_ERR_WASM_TRAP,
  LV2_WASM32_ERR_UNSUPPORTED,
};

/**
 * @brief Bitfield representing LV2 port classifications.
 * * Allows combining properties (e.g., PORT_AUDIO | PORT_INPUT).
 */
enum LV2_WASM32_Port_Class {
  PORT_AUDIO   = 1 << 0,
  PORT_CV      = 1 << 1,
  PORT_CONTROL = 1 << 2,
  PORT_INPUT   = 1 << 3,
  PORT_OUTPUT  = 1 << 4,
};

#define LV2_WASM32_PortClassAudio(in) ((in) & PORT_AUDIO)
#define LV2_WASM32_PortClassCV(in) ((in) & PORT_CV)
#define LV2_WASM32_PortClassControl(in) ((in) & PORT_CONTROL)
#define LV2_WASM32_PortClassInput(in) ((in) & PORT_INPUT)
#define LV2_WASM32_PortClassOutput(in) ((in) & PORT_OUTPUT)
#define LV2_WASM32_PortClassVector(in) \
  ((LV2_WASM32_PortClassAudio(in)) || (LV2_WASM32_PortClassCV(in)))

/**
 * @brief Creates an instance of the LV2 WASM32 plugin and initializes the VM.
 *
 * This function initializes the Wasmtime environment, loads the Wasm module,
 * links the required host imports (like memory allocation), and extracts the
 * LV2 exported functions. It pre-allocates Wasm guest memory for all ports
 * based on the provided port_info.
 *
 * @param[in] wasm_path      Path to the compiled WebAssembly (.wasm) module.
 * @param[in] port_info      Array of port classifications parsed by the host.
 * @param[in] port_count     Total number of ports in the plugin.
 * @param[in] max_block_size Maximum audio block size to process (used for VM
 * allocation).
 *
 * @return LV2_WASM32_Plugin* Pointer to the initialized instance, or NULL on
 * failure.
 */
LV2_WASM32_Plugin*
lv2_wasm32_plugin_create(const char*                 wasm_path,
                         const LV2_WASM32_Port_Info* port_info,
                         size_t                      port_count,
                         size_t                      max_block_size);

/**
 * @brief Destroys the plugin instance and safely tears down the Wasm VM.
 *
 * Frees all allocated memory, including the host-side structs and the
 * Wasmtime engine contexts.
 *
 * @param[in] instance The plugin instance to destroy.
 * @return int LV2_WASM32_SUCCESS on success, or an error code on failure.
 */
int
lv2_wasm32_plugin_destroy(LV2_WASM32_Plugin* instance);

/**
 * @brief Calls the LV2 instantiate callback inside the Wasm VM.
 *
 * Prepares the plugin's internal state. Note: Features and bundle paths
 * crossing the Wasm boundary may require special serialization logic.
 *
 * @param[in] instance      The plugin instance.
 * @param[in] sample_rate   The operating sample rate.
 * @param[in] bundle_path   The path to the LV2 bundle (must be mapped to VM if
 *                          used).
 * @param[in] features      Null-terminated array of LV2_Feature structs.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code.
 */
int
lv2_wasm32_plugin_instantiate(LV2_WASM32_Plugin*        instance,
                              double                    sample_rate,
                              const char*               bundle_path,
                              const LV2_Feature* const* features);

/**
 * @brief Connects a native host memory buffer to a plugin port.
 *
 * This function is real-time safe. It updates the `host_ptr` in the internal
 * port map. The actual copying of data to the Wasm VM occurs during `run()`.
 *
 * @param[in] instance The plugin instance.
 * @param[in] port_idx The index of the port to connect.
 * @param[in] data     Pointer to the host's native data buffer.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code if the index is
 * invalid.
 */
int
lv2_wasm32_plugin_connect_port(LV2_WASM32_Plugin* instance,
                               uint32_t           port_idx,
                               void*              data);

/**
 * @brief Activates the plugin.
 *
 * Forwards the activation call to the Wasm VM, allowing the plugin to
 * initialize its audio processing state or reset oscillators/filters.
 *
 * @param[in] instance The plugin instance.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code if the index is
 * invalid.
 */
int
lv2_wasm32_plugin_activate(LV2_WASM32_Plugin* instance);

/**
 * @brief Processes a block of audio.
 *
 * This is the core real-time processing loop. It copies data from the host
 * pointers to the Wasm virtual memory offsets based on the port map, triggers
 * the Wasm `run` function, and copies the resulting Wasm memory back to the
 * host output pointers.
 *
 * @param[in] instance  The plugin instance.
 * @param[in] n_samples The number of frames to process in this block.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code if the index is
 * invalid.
 */
int
lv2_wasm32_plugin_run(LV2_WASM32_Plugin* instance, uint32_t n_samples);

/**
 * @brief Deactivates the plugin.
 *
 * Forwards the deactivation call to the Wasm VM.
 *
 * @param[in] instance The plugin instance.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code if the index is
 * invalid.
 */
int
lv2_wasm32_plugin_deactivate(LV2_WASM32_Plugin* instance);

/**
 * @brief Cleans up the plugin's internal state.
 *
 * Forwards the cleanup call to the Wasm VM before host destruction occurs.
 *
 * @param[in] instance The plugin instance.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code if the index is
 * invalid.
 */
int
lv2_wasm32_plugin_cleanup(LV2_WASM32_Plugin* instance);

/**
 * @brief Retrieves extension data provided by the plugin.
 *
 * FIXME - Not implemented yet
 *
 * @param[in] instance The plugin instance (required to query VM memory).
 * @param[in] uri      The URI of the extension requested.
 * @return const void* Pointer to the native proxy struct, or NULL if
 * unsupported.
 */
const void*
lv2_wasm32_plugin_extension_data(LV2_WASM32_Plugin* instance, const char* uri);

#endif // LV2_WASM32_HOST_H_
