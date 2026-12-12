#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${1:-$ROOT_DIR/app_usa/out/switch2}"

cmake -S "$ROOT_DIR/app_usa" -B "$BUILD_DIR" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$ROOT_DIR/tools/switch/cmake/switch-devkitA64.cmake" \
  -DREXSDK_DIR="$ROOT_DIR/sdk" \
  -DREXGLUE_PLATFORM_SWITCH2=ON \
  -DNFSMW_PGO=

cmake --build "$BUILD_DIR" -j4
