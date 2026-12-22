#!/bin/sh
# Empaqueta MiLectorC para Linux (tar.gz + deb) usando CPack.
set -e

BUILD_DIR="${1:-build/release}"

root="$(CDPATH= cd -- "$(dirname -- "$0")/../.." && pwd)"
cd "$root"

cmake -S . -B "$BUILD_DIR" -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD_DIR" --parallel
cmake --build "$BUILD_DIR" --target package

echo "Paquetes generados en $BUILD_DIR"
