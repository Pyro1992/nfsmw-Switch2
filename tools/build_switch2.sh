#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="/home/kevin/nfsmw-nx2/app/out/switch2"
TOML_SRC="/home/kevin/nfsmw-nx2/app/nfsmw.toml"
TOML_DST="${BUILD_DIR}/nfsmw.toml"

cmake --build "$BUILD_DIR" -j"$(nproc)"
cp -a "$TOML_SRC" "$TOML_DST"

echo "Fertig: ${BUILD_DIR}/nfsmw.nro und ${TOML_DST} sind aktuell."
