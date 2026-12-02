#!/bin/bash
# decoder.wasm from the decoders of the oscilloscope (clang 15+, wasm-ld)
set -e
cd "$(dirname "$0")"
D=../../../../../apps_ds213/58_gabmini/source/Oscilloscope/Decode
clang++ --target=wasm32 -O2 -std=c++17 -nostdlib -fno-exceptions -fno-rtti -ffreestanding \
  -fno-builtin -D__WASM__ -I$D -Iinclude -Wl,--no-entry -Wl,--strip-all -Wl,--allow-undefined-file=/dev/null \
  -o ../decoder.wasm decoder_wasm.cpp $D/DecoderCore.cpp
ls -la ../decoder.wasm
