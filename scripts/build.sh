#!/bin/sh
# Configura, compila y ejecuta las pruebas de MiLectorC en Linux.
set -e

type="${1:-Debug}"
root="$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)"
build_dir="build/$(printf '%s' "$type" | tr '[:upper:]' '[:lower:]')"

cd "$root"
cmake -S . -B "$build_dir" -DCMAKE_BUILD_TYPE="$type"
cmake --build "$build_dir" --parallel
ctest --test-dir "$build_dir" --output-on-failure
