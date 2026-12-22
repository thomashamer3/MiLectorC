# Empaquetado para Windows

Genera un paquete ZIP con `milector.exe` y `milector-tui.exe` usando CPack.

## Requisitos

- CMake 3.20+ y un compilador C23 (MinGW-w64 o MSVC).

## Construir el paquete

```powershell
pwsh -File packaging/windows/package.ps1 -Config Release
```

El resultado queda en `build/release/MiLectorC-<version>-win64.zip`.

Equivalente manual:

```powershell
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --config Release
cmake --build build/release --target package --config Release
```

## Contenido del paquete

- `bin/milector.exe` — interfaz de línea de comandos.
- `bin/milector-tui.exe` — terminal interactiva.
- `share/doc/milector/` — documentación (SDD y guías).

No se empaquetan los datos del usuario (`%LOCALAPPDATA%\MiLectorC\`), que se
crean en el primer arranque.
