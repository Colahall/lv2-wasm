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
 * @file lv2_wasm32_host.c
 * @author Ayan Shafqat <ashafq@colahall.io>
 * @date 2026-03-14
 */

/**
 * The WASM plugin host implementation:
 *
 * References:
 * https://github.com/bytecodealliance/wasmtime/blob/main/examples/hello.c
 */

#include "lv2_wasm32_host.h"
#include "lv2_wasm32_utils.h"

#include <wasm.h>
#include <wasmtime.h>

#include <assert.h>
#include <stdlib.h>
#include <string.h>

#ifdef LOG
#  define LOG_MODULE_NAME "host"
#endif

#define STRING_C(str) str, (sizeof(str) - ((size_t)1))

struct LV2_WASM32_Plugin {
  // Lifetime & Context
  wasm_engine_t*    engine;
  wasmtime_store_t* store;

  // The live instance and its memory
  wasmtime_instance_t inst;
  wasmtime_memory_t   memory;

  // Allocator function in guest
  wasmtime_func_t f_aligned_alloc;
  wasmtime_func_t f_malloc;
  wasmtime_func_t f_free;

  // Parsed LV2 guest function handles (Extracted right after instantiation)
  wasmtime_func_t f_instantiate;
  wasmtime_func_t f_connect_port;
  wasmtime_func_t f_activate;
  wasmtime_func_t f_run;
  wasmtime_func_t f_deactivate;
  wasmtime_func_t f_cleanup;
  wasmtime_func_t f_extension_data;

  // The instantiated plugin handle inside the VM
  uint32_t lv2_instance;

  // Host to VM memory map
  LV2_WASM32_Port_Map* port_map;
  size_t               port_count;
  size_t               max_block_size;
};

/**
 * @brief Descriptor structure for the LV2 plugin as defined in the guest Wasm
 * module.
 */
typedef struct {
  uint32_t URI;
  uint32_t instantiate;
  uint32_t connect_port;
  uint32_t activate;
  uint32_t run;
  uint32_t deactivate;
  uint32_t cleanup;
  uint32_t extension_data;
} LV2_WASM32_Descriptor;

/***************************
 * Local function prototypes
 ***************************/

int
wasm_load_file(const char* path, wasm_byte_vec_t* out);

uint32_t
lv2_wasm_aligned_alloc(LV2_WASM32_Plugin* instance,
                       size_t             alignment,
                       size_t             size);
uint32_t
lv2_wasm_malloc(LV2_WASM32_Plugin* instance, size_t size);
void
lv2_wasm_free(LV2_WASM32_Plugin* instance, uint32_t offset);

/*********************
 * Some helpful macros
 *********************/

#define HANDLE_ERR(err, MSG)                                  \
  do {                                                        \
    if (err) {                                                \
      wasm_name_t msg;                                        \
      wasmtime_error_message(err, &msg);                      \
      LOG("%s: %.*s\n", MSG, (int)msg.size, (char*)msg.data); \
      wasm_name_delete(&msg);                                 \
      wasmtime_error_delete(err);                             \
      goto fail;                                              \
    }                                                         \
  } while (0)

#define HANDLE_TRAP(trap, MSG)                                \
  do {                                                        \
    if (trap) {                                               \
      wasm_name_t msg;                                        \
      wasm_trap_message(trap, &msg);                          \
      LOG("%s: %.*s\n", MSG, (int)msg.size, (char*)msg.data); \
      wasm_name_delete(&msg);                                 \
      wasm_trap_delete(trap);                                 \
      goto fail;                                              \
    }                                                         \
  } while (0)

#define POPULATE_FN_PTR(PLUGIN, DESC_FIELD, PLUGIN_FIELD)              \
  do {                                                                 \
    wasmtime_val_t val;                                                \
    if (!wasmtime_table_get(ctx, &table, desc->DESC_FIELD, &val) ||    \
        val.kind != WASMTIME_FUNCREF) {                                \
      LOG("invalid " #DESC_FIELD " function reference in descriptor"); \
      goto fail;                                                       \
    }                                                                  \
    PLUGIN->PLUGIN_FIELD = val.of.funcref;                             \
    LOG(#DESC_FIELD " function reference stored");                     \
  } while (0)

/******************************
 * API function implementations
 ******************************/

LV2_WASM32_Plugin*
lv2_wasm32_plugin_create(const char*                 wasm_path,
                         const LV2_WASM32_Port_Info* port_info,
                         size_t                      port_count,
                         size_t                      max_block_size)
{
  LOG("wasm_path = %s, port_info = %p, port_count = %zu, max_block_size = %zu",
      wasm_path,
      port_info,
      port_count,
      max_block_size);

  // Allocate the plugin struct
  LV2_WASM32_Plugin* plugin = calloc(1, sizeof(LV2_WASM32_Plugin));

  // Local variables for Wasm setup
  wasmtime_module_t*  module = NULL;
  wasmtime_context_t* ctx    = NULL;

  if (!plugin) {
    LOG("failed to allocate plugin struct");
    goto fail;
  }

  // Allocate the port map
  plugin->port_map       = calloc(port_count, sizeof(LV2_WASM32_Port_Map));
  plugin->port_count     = port_count;
  plugin->max_block_size = max_block_size;

  if (!plugin->port_map) {
    LOG("failed to allocate port map");
    goto fail;
  }

  // Copy port class info from the provided port_info array to the plugin's port
  // map
  for (size_t i = 0; i < port_count; ++i) {
    plugin->port_map[i].port_class = port_info[i].port_class;
  }

  // Start the WASM initialization and plugin instantiation process
  if (!(plugin->engine = wasm_engine_new())) {
    LOG("failed to create WASM engine");
    goto fail;
  }

  LOG("WASM engine created successfully");

  // Initialize the store
  if (!(plugin->store = wasmtime_store_new(plugin->engine, NULL, NULL))) {
    LOG("failed to create WASM store");
    goto fail;
  }

  // Get the context from the store for later use
  ctx = wasmtime_store_context(plugin->store);

  LOG("WASM store created successfully");

  // Load and compile the Wasm module
  do {
    // Load the Wasm module from the specified path
    wasm_byte_vec_t wasm_bytes;

    if (wasm_load_file(wasm_path, &wasm_bytes) != LV2_WASM32_SUCCESS) {
      LOG("failed to load Wasm module from path: %s", wasm_path);
      goto fail;
    }

    // Compile the module
    wasmtime_error_t* err = wasmtime_module_new(
      plugin->engine, (uint8_t*)wasm_bytes.data, wasm_bytes.size, &module);

    // Check for errors during compilation
    HANDLE_ERR(err, "Failed to compile WASM module");

    // Clean up the byte vector after compilation
    wasm_byte_vec_delete(&wasm_bytes);
  } while (0);

  LOG("WASM module loaded and compiled successfully");

  // Configure WASI
  do {
    wasi_config_t* wasi_config = wasi_config_new();

    if (!wasi_config) {
      LOG("failed to create WASI config");
      goto fail;
    }

    // Configure WASI to inherit standard IO streams from the host process
    wasi_config_inherit_stdout(wasi_config);
    wasi_config_inherit_stderr(wasi_config);
    wasi_config_inherit_stdin(wasi_config);

    // Attach the config to the CONTEXT, not the linker!
    // Wasmtime takes ownership of wasi_config here.
    wasmtime_error_t* err = wasmtime_context_set_wasi(ctx, wasi_config);

    HANDLE_ERR(err, "Failed to attach WASI config to context");
  } while (0);

  LOG("WASI configuration completed");

  // Linker setup
  do {
    wasm_trap_t*       trap   = NULL;
    wasmtime_linker_t* linker = wasmtime_linker_new(plugin->engine);

    if (!linker) {
      LOG("failed to create WASM linker");
      goto fail;
    }

    wasmtime_error_t* err = wasmtime_linker_define_wasi(linker);
    HANDLE_ERR(err, "Failed to define WASI in linker");

    // Instantiate the module
    err =
      wasmtime_linker_instantiate(linker, ctx, module, &plugin->inst, &trap);

    HANDLE_ERR(err, "Failed to instantiate module");
    HANDLE_TRAP(trap, "Module instantiation trapped");

    // Initialize WASI libc if the module exports the _initialize function
    wasmtime_extern_t ext;

    if (wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("_initialize"), &ext)) {
      if (ext.kind == WASMTIME_EXTERN_FUNC) {
        wasmtime_func_t f_init = ext.of.func;
        err = wasmtime_func_call(ctx, &f_init, NULL, 0, NULL, 0, &trap);

        HANDLE_ERR(err, "Failed to call _initialize");
        HANDLE_TRAP(trap, "_initialize trapped");

        LOG("WASI libc initialized successfully");
      }
    }

    // Get the allocator functions from the guest module for later use
    if (wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("lv2_wasm32_aligned_alloc"), &ext)) {
      if (ext.kind == WASMTIME_EXTERN_FUNC) {
        plugin->f_aligned_alloc = ext.of.func;
        LOG("Found lv2_wasm32_aligned_alloc export and stored function "
            "reference");
      }
    }

    if (wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("lv2_wasm32_alloc"), &ext)) {
      if (ext.kind == WASMTIME_EXTERN_FUNC) {
        plugin->f_malloc = ext.of.func;
        LOG("Found lv2_wasm32_alloc export and stored function reference");
      }
    }

    if (wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("lv2_wasm32_free"), &ext)) {
      if (ext.kind == WASMTIME_EXTERN_FUNC) {
        plugin->f_free = ext.of.func;
        LOG("Found lv2_wasm32_free export and stored function reference");
      }
    }

    wasmtime_linker_delete(linker);
  } while (0);

  LOG("WASM linker setup completed");

  // Fetch the exported memory and store them in the plugin struct for later use
  do {
    wasmtime_extern_t ext;

    if (!wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("memory"), &ext)) {
      LOG("failed to find memory export in module");
      goto fail;
    }

    if (ext.kind != WASMTIME_EXTERN_MEMORY) {
      LOG("export 'memory' is not a memory");
      goto fail;
    }

    plugin->memory = ext.of.memory;
    LOG("exported memory found and stored in plugin struct");
  } while (0);

  do {
    wasmtime_extern_t ext;
    wasmtime_table_t  table;

    // Fetch the indirect function table for later use in calling guest
    // functions
    if (!wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("__indirect_function_table"), &ext)) {
      LOG("failed to find __indirect_function_table export in module");
      goto fail;
    }

    if (ext.kind != WASMTIME_EXTERN_TABLE) {
      LOG("export '__indirect_function_table' is not a table");
      goto fail;
    }

    table = ext.of.table;
    LOG("exported __indirect_function_table found");

    // Get LV2 descriptor from the guest
    if (!wasmtime_instance_export_get(
          ctx, &plugin->inst, STRING_C("lv2_descriptor"), &ext)) {
      LOG("failed to find lv2_descriptor export in module");
      goto fail;
    }

    if (ext.kind != WASMTIME_EXTERN_FUNC) {
      LOG("export 'lv2_descriptor' is not a function");
      goto fail;
    }

    // Call the lv2_descriptor function to get the plugin descriptor struct from
    // the guest
    wasmtime_func_t f_desc = ext.of.func;

    wasmtime_val_t args[1];
    wasmtime_val_t results[1];

    args[0].kind   = WASMTIME_I32;
    args[0].of.i32 = 0; // index 0 for the first (and only) plugin descriptor

    wasmtime_error_t* err =
      wasmtime_func_call(ctx, &f_desc, args, 1, results, 1, NULL);

    HANDLE_ERR(err, "Failed to call lv2_descriptor");

    uint32_t lv2_desc_ptr = results[0].of.i32;
    LOG("Value of lv2_descriptor pointer: %u", lv2_desc_ptr);

    // Read the descriptor struct from the guest memory
    uint8_t* mem      = wasmtime_memory_data(ctx, &plugin->memory);
    size_t   mem_size = wasmtime_memory_data_size(ctx, &plugin->memory);

    if ((size_t)lv2_desc_ptr + sizeof(LV2_WASM32_Descriptor) > mem_size) {
      LOG("descriptor pointer out of bounds");
      goto fail;
    }

    const LV2_WASM32_Descriptor* desc =
      (const LV2_WASM32_Descriptor*)(mem + lv2_desc_ptr);

    // If URI is valid, log it and store function pointers from the descriptor
    const char* uri_str = (const char*)(mem + desc->URI);

    if (!uri_str || desc->URI >= mem_size) {
      LOG("invalid URI pointer in descriptor");
      goto fail;
    }

    if (uri_str) {
      LOG("Plugin URI: %s", (const char*)uri_str);
      POPULATE_FN_PTR(plugin, instantiate, f_instantiate);
      POPULATE_FN_PTR(plugin, connect_port, f_connect_port);
      POPULATE_FN_PTR(plugin, activate, f_activate);
      POPULATE_FN_PTR(plugin, run, f_run);
      POPULATE_FN_PTR(plugin, deactivate, f_deactivate);
      POPULATE_FN_PTR(plugin, cleanup, f_cleanup);
      POPULATE_FN_PTR(plugin, extension_data, f_extension_data);
    }
  } while (0);

  // Populate the memory in the vm with the initial port map based on the
  // provided port_info array
  do {
    // 16-byte alignment for SIMD types
    const uint32_t alignment = 16;
    const uint32_t size      = max_block_size * sizeof(float);

    uint32_t scalar_ptr = lv2_wasm_malloc(plugin, port_count * sizeof(float));

    if (scalar_ptr == 0) {
      LOG("failed to allocate memory in VM for port map");
      goto fail;
    }

    for (size_t i = 0; i < port_count; ++i) {
      // Audio ports gets a block of memory
      if (LV2_WASM32_PortClassVector(plugin->port_map[i].port_class)) {
        uint32_t block_ptr = lv2_wasm_aligned_alloc(plugin, alignment, size);

        if (block_ptr == 0) {
          LOG("failed to allocate aligned memory in VM for port %zu", i);
          goto fail;
        }

        plugin->port_map[i].guest_offset = block_ptr;
      } else {
        plugin->port_map[i].guest_offset = scalar_ptr + (i * sizeof(float));
      }

      LOG("Port %zu: class = 0x%X, guest offset = %u",
          i,
          plugin->port_map[i].port_class,
          plugin->port_map[i].guest_offset);
    }
  } while (0);

  // Delete the compiled module as it's no longer needed after instantiation
  if (module) {
    wasmtime_module_delete(module);
  }

  return plugin;

fail:
  if (module) {
    wasmtime_module_delete(module);
  }

  lv2_wasm32_plugin_destroy(plugin);
  return NULL;
}

int
lv2_wasm32_plugin_destroy(LV2_WASM32_Plugin* instance)
{
  LOG("instance %p", instance);

  if (!instance) {
    LOG("invalid plugin instance");
    return LV2_WASM32_ERR_INVALID_ARGUMENT;
  }

  // Clean up resources before returning
  if (instance->store) {
    wasmtime_store_delete(instance->store);
  }

  if (instance->engine) {
    wasm_engine_delete(instance->engine);
  }

  free(instance->port_map);
  free(instance);

  LOG("plugin instance destroyed successfully");
  return LV2_WASM32_SUCCESS;
}

int
lv2_wasm32_plugin_instantiate(LV2_WASM32_Plugin*        instance,
                              double                    sample_rate,
                              const char*               bundle_path,
                              const LV2_Feature* const* features)
{
  LOG("instance %p, sample_rate %f, bundle_path %s, features %p",
      instance,
      sample_rate,
      bundle_path,
      features);

  assert(instance);

  wasmtime_context_t* ctx        = wasmtime_store_context(instance->store);
  wasmtime_val_t      args[4]    = {0};
  wasmtime_val_t      results[1] = {0};
  wasm_trap_t*        trap       = NULL;

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  args[1].kind   = WASMTIME_F64;
  args[1].of.f64 = sample_rate;

  // For simplicity, we're passing a null pointer for the bundle path and
  // features.
  // FIXME - This will require proper serialization and memory management to
  // pass
  args[2].kind   = WASMTIME_I32;
  args[2].of.i32 = 0;

  args[3].kind   = WASMTIME_I32;
  args[3].of.i32 = 0;

  wasmtime_error_t* err = wasmtime_func_call(
    ctx, &instance->f_instantiate, args, 4, results, 1, &trap);

  instance->lv2_instance = results[0].of.i32;

  HANDLE_ERR(err, "Failed to call instantiate()");
  HANDLE_TRAP(trap, "instantiate() trapped");

  LOG("Plugin instance created with handle: %u", instance->lv2_instance);

  return LV2_WASM32_SUCCESS;

fail:
  return LV2_WASM32_ERR_WASM_TRAP;
}

int
lv2_wasm32_plugin_connect_port(LV2_WASM32_Plugin* instance,
                               uint32_t           port_idx,
                               void*              data)
{
  LOG("instance %p, port_idx %u, data %p", instance, port_idx, data);

  assert(instance);
  assert(data);

  if (port_idx >= instance->port_count) {
    LOG("invalid port index: %u (valid range: 0-%zu)",
        port_idx,
        instance->port_count - 1);
    return LV2_WASM32_ERR_INVALID_ARGUMENT;
  }

  wasmtime_context_t* ctx  = wasmtime_store_context(instance->store);
  wasm_trap_t*        trap = NULL;

  wasmtime_val_t args[3] = {0};

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  args[1].kind   = WASMTIME_I32;
  args[1].of.i32 = port_idx;

  args[2].kind   = WASMTIME_I32;
  args[2].of.i32 = (int32_t)instance->port_map[port_idx].guest_offset;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_connect_port, args, 3, NULL, 0, &trap);

  HANDLE_ERR(err, "Failed to call connect_port()");
  HANDLE_TRAP(trap, "connect_port() trapped");

  // Update the host pointer in the port map for the specified port index
  instance->port_map[port_idx].host_ptr = data;
  LOG("Port %u connected to host data pointer %p", port_idx, data);

  // Map the guest offset to the plugin's internal port map for later
  LOG("Port %u mapped to guest offset %u",
      port_idx,
      instance->port_map[port_idx].guest_offset);

  return LV2_WASM32_SUCCESS;

fail:
  return LV2_WASM32_ERR_WASM_TRAP;
}

int
lv2_wasm32_plugin_activate(LV2_WASM32_Plugin* instance)
{
  LOG("instance %p", instance);

  assert(instance);

  wasmtime_context_t* ctx  = wasmtime_store_context(instance->store);
  wasm_trap_t*        trap = NULL;

  wasmtime_val_t args[1] = {0};

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_activate, args, 1, NULL, 0, &trap);

  HANDLE_ERR(err, "Failed to call activate()");
  HANDLE_TRAP(trap, "activate() trapped");

  LOG("Plugin activated successfully");
  return LV2_WASM32_SUCCESS;

fail:
  return LV2_WASM32_ERR_WASM_TRAP;
}

int
lv2_wasm32_plugin_run(LV2_WASM32_Plugin* instance, uint32_t n_samples)
{
  assert(instance);
  assert(n_samples <= instance->max_block_size);

  wasmtime_context_t* ctx = wasmtime_store_context(instance->store);
  uint8_t*            mem = wasmtime_memory_data(ctx, &instance->memory);

  // Copy INPUT data: Host memory -> Wasm guest memory
  for (size_t i = 0; i < instance->port_count; ++i) {
    LV2_WASM32_Port_Map* port = &instance->port_map[i];

    if (!port->host_ptr || !LV2_WASM32_PortClassInput(port->port_class)) {
      continue;
    }

    void* guest_ptr = mem + port->guest_offset;

    if (LV2_WASM32_PortClassVector(port->port_class)) {
      memcpy(guest_ptr, port->host_ptr, n_samples * sizeof(float));
    } else if (LV2_WASM32_PortClassControl(port->port_class)) {
      memcpy(guest_ptr, port->host_ptr, sizeof(float));
    }
  }

  // Call the Wasm run() function
  wasmtime_val_t args[2];
  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  args[1].kind   = WASMTIME_I32;
  args[1].of.i32 = (int32_t)n_samples;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_run, args, 2, NULL, 0, NULL);

  if (err) {
    wasmtime_error_delete(err);
    return LV2_WASM32_ERR_WASM_TRAP;
  }

  // NOTE: If the Wasm module allocates memory during run(), the linear memory
  // might shift. We re-fetch the pointer just to be strictly safe.
  mem = wasmtime_memory_data(ctx, &instance->memory);

  // Copy OUTPUT data: Wasm guest memory -> Host native memory
  for (size_t i = 0; i < instance->port_count; ++i) {
    LV2_WASM32_Port_Map* port = &instance->port_map[i];

    if (!port->host_ptr || !LV2_WASM32_PortClassOutput(port->port_class)) {
      continue;
    }

    void* guest_ptr = mem + port->guest_offset;

    if (LV2_WASM32_PortClassVector(port->port_class)) {
      memcpy(port->host_ptr, guest_ptr, n_samples * sizeof(float));
    } else if (LV2_WASM32_PortClassControl(port->port_class)) {
      memcpy(port->host_ptr, guest_ptr, sizeof(float));
    }
  }

  return LV2_WASM32_SUCCESS;
}

int
lv2_wasm32_plugin_deactivate(LV2_WASM32_Plugin* instance)
{
  LOG("instance %p", instance);

  assert(instance);

  wasmtime_context_t* ctx  = wasmtime_store_context(instance->store);
  wasm_trap_t*        trap = NULL;

  wasmtime_val_t args[1] = {0};

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_deactivate, args, 1, NULL, 0, &trap);

  HANDLE_ERR(err, "Failed to call deactivate()");
  HANDLE_TRAP(trap, "deactivate() trapped");

  LOG("Plugin deactivated successfully");
  return LV2_WASM32_SUCCESS;

fail:
  return LV2_WASM32_ERR_WASM_TRAP;
}

int
lv2_wasm32_plugin_cleanup(LV2_WASM32_Plugin* instance)
{
  assert(instance);

  LOG("instance %p", instance);

  wasmtime_context_t* ctx  = wasmtime_store_context(instance->store);
  wasm_trap_t*        trap = NULL;

  wasmtime_val_t args[1] = {0};

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)instance->lv2_instance;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_cleanup, args, 1, NULL, 0, &trap);

  HANDLE_ERR(err, "Failed to call cleanup()");
  HANDLE_TRAP(trap, "cleanup() trapped");

  LOG("Plugin cleanup completed successfully");
  return LV2_WASM32_SUCCESS;

fail:
  return LV2_WASM32_ERR_WASM_TRAP;
}

const void*
lv2_wasm32_plugin_extension_data(LV2_WASM32_Plugin* instance, const char* uri)
{
  (void)instance;
  (void)uri;

  // FIXME: Implementation requires querying the VM for the native extension
  // proxy

  assert(0);

  return NULL;
}

/**
 * @brief Loads a Wasm module from a file and returns its contents as a byte
 * vector.
 *
 * @param[in] path  Path to the Wasm file to be loaded.
 * @param[out] out  Pointer to the byte vector where the file contents will be
 *                  stored.
 *
 * @return int LV2_WASM32_SUCCESS on success, or an error code on failure.
 */
int
wasm_load_file(const char* path, wasm_byte_vec_t* out)
{
  if (!out || !path) {
    LOG("invalid arguments: path = %p, out = %p", path, out);
    return LV2_WASM32_ERR_INVALID_ARGUMENT;
  }

  int   retval = LV2_WASM32_SUCCESS;
  FILE* file   = fopen(path, "rb");

  if (!file) {
    LOG("failed to open file: %s", path);
    retval = LV2_WASM32_ERR_INVALID_ARGUMENT;
    goto fail;
  }

  // Read the entire file into the byte vector
  fseek(file, 0, SEEK_END);
  size_t file_size = (size_t)ftell(file);
  rewind(file);

  wasm_byte_vec_new_uninitialized(out, file_size);

  if (fread(out->data, 1, file_size, file) != file_size) {
    LOG("Failed to read the entire file: %s", path);
    retval = LV2_WASM32_ERR_INVALID_ARGUMENT;
    goto fail;
  }

  fclose(file);
  return retval;

fail:
  if (file) {
    fclose(file);
  }

  if (out) {
    wasm_byte_vec_delete(out);
  }

  return retval;
}

uint32_t
lv2_wasm_aligned_alloc(LV2_WASM32_Plugin* instance,
                       size_t             alignment,
                       size_t             size)
{
  LOG("instance %p, alignment %zu, size %zu", instance, alignment, size);

  assert(instance);

  // Call inside the VM to allocate aligned memory and return the offset to the
  // allocated block
  wasmtime_context_t* ctx        = wasmtime_store_context(instance->store);
  wasmtime_val_t      args[2]    = {0};
  wasmtime_val_t      results[1] = {0};
  wasm_trap_t*        trap       = NULL;

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)alignment;

  args[1].kind   = WASMTIME_I32;
  args[1].of.i32 = (int32_t)size;

  wasmtime_error_t* err = wasmtime_func_call(
    ctx, &instance->f_aligned_alloc, args, 2, results, 1, &trap);

  HANDLE_ERR(err, "Failed to call aligned_alloc()");
  HANDLE_TRAP(trap, "aligned_alloc() trapped");

  uint32_t offset = (uint32_t)results[0].of.i32;
  LOG("Allocated aligned memory block of size %zu with alignment %zu at offset "
      "%u",
      size,
      alignment,
      offset);

  return offset;

fail:
  return 0;
}

uint32_t
lv2_wasm_malloc(LV2_WASM32_Plugin* instance, size_t size)
{
  LOG("instance %p, size %zu", instance, size);
  assert(instance);

  // Call inside the VM to allocate memory and return the offset to the
  // allocated block
  wasmtime_context_t* ctx        = wasmtime_store_context(instance->store);
  wasmtime_val_t      args[1]    = {0};
  wasmtime_val_t      results[1] = {0};
  wasm_trap_t*        trap       = NULL;

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)size;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_malloc, args, 1, results, 1, &trap);

  HANDLE_ERR(err, "Failed to call malloc()");
  HANDLE_TRAP(trap, "malloc() trapped");

  return (uint32_t)results[0].of.i32;

fail:
  return 0;
}

void
lv2_wasm_free(LV2_WASM32_Plugin* instance, uint32_t offset)
{
  LOG("instance %p, offset %u", instance, offset);
  assert(instance);

  // Call inside the VM to free the memory block at the specified offset
  wasmtime_context_t* ctx     = wasmtime_store_context(instance->store);
  wasmtime_val_t      args[1] = {0};
  wasm_trap_t*        trap    = NULL;

  args[0].kind   = WASMTIME_I32;
  args[0].of.i32 = (int32_t)offset;

  wasmtime_error_t* err =
    wasmtime_func_call(ctx, &instance->f_free, args, 1, NULL, 0, &trap);

  HANDLE_ERR(err, "Failed to call free()");
  HANDLE_TRAP(trap, "free() trapped");

fail:
  LOG("Freed memory block at offset %u", offset);
  return;
}