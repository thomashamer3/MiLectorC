# Empaquetado para Linux

Genera paquetes `.tar.gz` y `.deb` con CPack.

## Requisitos

- CMake 3.20+, un compilador C23 (GCC 14+/Clang 18+).
- Para el `.deb`: la herramienta `dpkg` (paquete `dpkg-dev`).

## Construir el paquete

```sh
sh packaging/linux/package.sh
```

El resultado queda en `build/release/`:

- `MiLectorC-<version>-Linux.tar.gz`
- `MiLectorC-<version>-Linux.deb`

Equivalente manual:

```sh
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --parallel
cmake --build build/release --target package
```

## Instalación

```sh
sudo dpkg -i MiLectorC-<version>-Linux.deb     # o:
sudo cmake --install build/release
```

Los binarios se instalan en `bin/` (`milector`, `milector-tui`) y la
documentación en `share/doc/milector/`.
