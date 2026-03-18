# ---- Config ---------------------------------------------------------------

build_dir := "build"
plugin_dir := "plugin.lv2"
wasm_lib_dir:= "lib/wasm"
build_plugin_dir := build_dir + "/plugin.lv2"


wasi_sdk_dir := "wasi-sdk"
wasi_sdk_version := "30"
wasi_clang := wasi_sdk_dir + "/bin/clang"

wasmtime_dir := "wasmtime-dev"
wasmtime_version := "42.0.1"
wasmtime_include := wasmtime_dir + "/include"
wasmtime_lib := wasmtime_dir + "/lib"

target_arch := if arch() == "x86_64" { "x86_64" } \
        else if arch() == "aarch64" { "arm64" } \
        else { error("Unsupported architecture") }

target_os := if os() == "linux" { "linux" } \
             else if os() == "macos" { "macos" } \
             else { error("Unsupported OS") }


# Adjust if your LV2 headers live elsewhere.
lv2_flags := `pkg-config --cflags lv2`

# Override from CLI if needed:
#   just build WASI_CLANG=/path/to/clang
WASI_CLANG := wasi_clang
WASMTIME_PREFIX := wasmtime_dir

# ---- Default --------------------------------------------------------------

default: build

build: build-wasm build-host

run: build
    #!/usr/bin/env bash
    set -euo pipefail

    pushd {{justfile_directory()}}/{{build_dir}} >/dev/null

    if [[ "{{os()}}" == "macos" ]]; then
        env \
          DYLD_LIBRARY_PATH="{{justfile_directory()}}/{{WASMTIME_PREFIX}}/lib${DYLD_LIBRARY_PATH:+:$DYLD_LIBRARY_PATH}" \
          RUST_BACKTRACE=1 \
          ./host
    else
        env \
          LD_LIBRARY_PATH="{{justfile_directory()}}/{{WASMTIME_PREFIX}}/lib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}" \
          RUST_BACKTRACE=1 \
          ./host
    fi

    popd >/dev/null

clean:
    rm -rf {{build_dir}}

distclean: clean
    rm -rf {{wasi_sdk_dir}} {{wasmtime_dir}}

# ---- Directory setup ------------------------------------------------------
mkdirs:
    mkdir -p {{build_plugin_dir}}

# ---- Wasm plugin build ----------------------------------------------------

# LV2 headers are needed to build the wasm plugin
# In linux environments, /usr/include needs to be added for wasi-sdk
# So, lv2 header files are correctly included in the plugin.wasm build
build-wasm: deps mkdirs
    #!/usr/bin/env bash
    set -euo pipefail

    if [[ "{{os()}}" == "linux" && ! -f {{build_dir}}/lv2.h ]]; then
      cp -r /usr/include/lv2 {{build_dir}}/
      cp /usr/include/lv2.h {{build_dir}}/
    fi

    "{{WASI_CLANG}}" -O2 -Wall -Wextra --target=wasm32-wasip1 \
      -mexec-model=reactor \
      -Wl,--export-table \
      {{ if os() == "linux" { "-I " + build_dir } else { "" } }} \
      {{lv2_flags}} \
      -I include/lv2_wasm32 \
      {{plugin_dir}}/plugin.c \
      {{wasm_lib_dir}}/lv2_wasm32_lib.c \
      -o {{build_plugin_dir}}/plugin.wasm

    cp {{plugin_dir}}/*.ttl {{build_plugin_dir}}/

# ---- Host build -----------------------------------------------------------

build-host: deps mkdirs
    cc \
      -O2 \
      -fsanitize=address,undefined \
      {{lv2_flags}} \
      -I"{{WASMTIME_PREFIX}}/include" \
      -Iinclude \
      -Iinclude/lv2_wasm32 \
      host/lv2_wasm32_host.c \
      host/main.c \
      -L"{{WASMTIME_PREFIX}}/lib" \
      -lwasmtime \
      -lm \
      -o {{build_dir}}/host

# ---- Combined helpers -----------------------------------------------------

rebuild: clean build

test: run

# ---- Dependency fetch steps (interactive / not automatic) -----------------

fetch-wasi-sdk:
    #!/usr/bin/env bash
    set -euo pipefail

    [[ -d "{{wasi_sdk_dir}}" ]] && { echo "wasi-sdk already exists at {{wasi_sdk_dir}}"; exit 0; }

    url="https://github.com/WebAssembly/wasi-sdk/releases/download/wasi-sdk-{{wasi_sdk_version}}/wasi-sdk-{{wasi_sdk_version}}.0-{{target_arch}}-{{target_os}}.tar.gz"

    echo "wasi-sdk version:  {{wasi_sdk_version}}"
    echo "Architecture:      {{target_arch}}"
    echo "OS:                {{target_os}}"
    echo "URL:               $url"

    wget --show-progress -O "wasi-sdk.tar.gz" "$url" || { echo "Error: URL not found: $url"; exit 1; }
    tar -xzf wasi-sdk.tar.gz
    mv wasi-sdk-{{wasi_sdk_version}}.0-{{target_arch}}-{{target_os}} {{wasi_sdk_dir}}
    rm wasi-sdk.tar.gz

    echo "Installed wasi-sdk in {{wasi_sdk_dir}}"

fetch-wasmtime:
    #!/usr/bin/env bash
    set -euo pipefail

    [[ -d "{{wasmtime_dir}}" ]] && { echo "wasmtime already exists at {{wasmtime_dir}}"; exit 0; }

    url="https://github.com/bytecodealliance/wasmtime/releases/download/v{{wasmtime_version}}/wasmtime-v{{wasmtime_version}}-{{arch()}}-{{target_os}}-c-api.tar.xz"

    echo "wasmtime version:  {{wasmtime_version}}"
    echo "Architecture:      {{arch()}}"
    echo "OS:                {{target_os}}"
    echo "URL:               $url"

    wget --show-progress -O "wasmtime.tar.xz" "$url" || { echo "Error: URL not found: $url"; exit 1; }
    tar -xJf wasmtime.tar.xz
    mv wasmtime-v{{wasmtime_version}}-{{arch()}}-{{target_os}}-c-api {{wasmtime_dir}}
    rm wasmtime.tar.xz

    echo "Installed wasmtime in {{wasmtime_dir}}"

deps:
    #!/usr/bin/env bash
    if [[ -d "{{wasi_sdk_dir}}" && -d "{{wasmtime_dir}}" ]]; then
        echo "All dependencies already exist."
    else
        echo "Dependencies are missing."
        echo "Dependency fetch is manual by design."
        echo "Run one of:"
        echo "  just fetch-wasi-sdk"
        echo "  just fetch-wasmtime"
        echo "  just fetch-deps"
        exit 1
    fi

fetch-deps: fetch-wasi-sdk fetch-wasmtime

# ---- Utility --------------------------------------------------------------

show-config:
    @echo "build_dir        = {{build_dir}}"
    @echo "plugin_dir       = {{plugin_dir}}"
    @echo "WASI_CLANG       = {{WASI_CLANG}}"
    @echo "WASMTIME_PREFIX  = {{WASMTIME_PREFIX}}"
