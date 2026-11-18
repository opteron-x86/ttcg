#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")/.."
source tools/build-env.sh
python3 tools/setup-dependencies.py
export XWIN_SYSROOT="${XWIN_SYSROOT:-$PWD/build/toolchain/xwin}"
# DirectXTK's port builds its shader compiler with LLVM-MinGW whenever vcpkg rebuilds it.
mingw_dir=$(python3 -c 'import json; print(json.load(open("cmake/dependencies.json"))["llvm_mingw"]["directory"])')
export LLVM_MINGW_BIN="${LLVM_MINGW_BIN:-$PWD/build/toolchain/$mingw_dir/bin}"
export CMAKE_BUILD_PARALLEL_LEVEL="${CMAKE_BUILD_PARALLEL_LEVEL:-4}"
export VCPKG_MAX_CONCURRENCY="${VCPKG_MAX_CONCURRENCY:-4}"
mkdir -p build/vcpkg-cache
export VCPKG_BINARY_SOURCES="${VCPKG_BINARY_SOURCES:-clear;files,$PWD/build/vcpkg-cache,readwrite}"
cmake --preset linux-msvc-tessera
cmake --build --preset linux-msvc-tessera
