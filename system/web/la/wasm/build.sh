#!/bin/bash
# la_decoder.wasm from the decoders of the logic analyzer (clang 15+, wasm-ld)
set -e
cd "$(dirname "$0")"
clang++ --target=wasm32 -O2 -std=c++17 -nostdlib -fno-exceptions -fno-rtti -ffreestanding \
  -fno-builtin -D__WASM__ -Iinclude -Wl,--no-entry -Wl,--strip-all -Wl,--allow-undefined-file=/dev/null \
  -o ../la_decoder.wasm la_wasm.cpp
ls -la ../la_decoder.wasm
