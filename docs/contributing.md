# Guía de contribución

## Requisitos

- CMake 3.20 o superior.
- Un compilador con soporte de C23 (GCC 14+, Clang 18+, MSVC o MinGW).
- `ctest` para ejecutar las pruebas.

## Compilar y probar

```sh
cmake --preset mingw-debug      # Windows
cmake --preset linux-debug      # Linux
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

Sanitizadores (GCC/Clang):

```sh
cmake -S . -B build/asan -DMILECTOR_ENABLE_SANITIZERS=ON
cmake --build build/asan
ctest --test-dir build/asan --output-on-failure
```

## Estilo

- **C23** con tipos explícitos y conversiones controladas.
- Funciones pequeñas con responsabilidad única.
- Comprobación de errores en todas las operaciones de archivo y memoria.
- Gestión de recursos con pares de inicialización/liberación.
- Sin dependencias externas salvo las justificadas; la biblioteca estándar
  siempre que sea suficiente.
- Llaves en línea propia, indentación de cuatro espacios, sin tabulaciones.
- Los comentarios son escasos y explican el *porqué*, no el *qué*.

## Estructura de una aportación

1. Añade o amplía las pruebas (unitaria, integración o formato).
2. Registra formatos nuevos en `milector_detect_format` y
   `milector_reader_open`.
3. Actualiza la documentación afectada (`docs/`).
4. Asegúrate de que `ctest` pasa sin warnings nuevos.

## Fixtures

Los archivos de prueba se regeneran con:

```sh
pwsh -File scripts/generate_fixtures.ps1
```

Consulta `tests/fixtures/README.md`.
