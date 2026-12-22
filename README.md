# MiLectorC

MiLectorC es una aplicación de consola escrita en **C23** para crear y
administrar una biblioteca personal de documentos **100 % offline**. Permite
importar archivos, leerlos por consola con paginación adaptativa, organizarlos
en colecciones y conservar el progreso de lectura en **SQLite**.

- Interfaz de línea de comandos (`milector`).
- Interfaz interactiva de terminal (`milector-tui`).
- Sin cuentas, sin telemetría y sin conexión a Internet.
- Datos del usuario fuera del repositorio y de la carpeta de instalación.

El diseño completo está en [SDD.md](SDD.md).

## Formatos admitidos

| Formato | Estado | Notas |
|---|---|---|
| TXT / CSV | Soportado | Lectura directa y paginación adaptativa |
| Markdown | Soportado | Parser que convierte a texto plano |
| EPUB | Soportado | ZIP + OPF, navegación por capítulos |
| PDF | Soportado | Extracción de texto y navegación por páginas |
| HTML / XHTML | Soportado | Extracción del contenido legible |
| DOCX | Soportado | WordprocessingML |
| ODT | Soportado | OpenDocument Text |
| RTF | Soportado | Texto enriquecido básico |

Los formatos binarios o desconocidos se almacenan con metadatos, pero no
necesariamente son legibles. Consulta las limitaciones en
[docs/formats.md](docs/formats.md).

## Compilación

Requisitos: CMake 3.20+, un compilador con soporte de C23 (GCC 14+/Clang 18+
en Linux, MSVC o MinGW en Windows).

```sh
cmake --preset mingw-debug      # o linux-debug
cmake --build build/debug
ctest --test-dir build/debug --output-on-failure
```

Sin presets:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

Hay scripts de conveniencia en `scripts/` (`build.ps1`, `build.sh`).

## Uso

```sh
milector init                       # crea la estructura y la base de datos
milector import "./libro.epub"      # importa uno o varios documentos
milector import "./biblioteca" -r   # importa una carpeta (recursivo)
milector import "./libro.epub" -f   # fuerza una copia si ya existe (-y omite)
milector list                       # lista la biblioteca (muestra el ID)
milector search "Tolkien"           # busca por título, autor o archivo
milector read <n>                   # lee con paginación adaptativa
milector favorite <n>               # marca como favorito
milector collection-new Favoritos   # crea una colección
milector backup                     # copia de seguridad de la base de datos
milector restore <archivo>          # restaura desde una copia
milector clear                      # limpia la pantalla de la consola
milector-tui                        # menú interactivo (opciones numéricas)
```

El identificador `<n>` es el número que muestra `milector list`: un entero
autoincremental que se reutiliza al eliminar documentos.

La lista se ordena por defecto agrupando por estado **Leyendo**, **Terminado**
y **Sin Leer**, y dentro de cada grupo por ID ascendente.

Al reimportar un documento ya existente, `milector` pregunta si deseas otra
copia (si la entrada es interactiva). `-y`/`--yes` omite los duplicados sin
preguntar y `-f`/`--force` importa siempre una copia nueva.

Durante la lectura: `n` siguiente, `p` anterior, `g` inicio, `G` fin,
`[`/`]` capítulo o página, `q` salir.

## Estructura del proyecto

```
include/milector/   Cabeceras públicas del núcleo
src/                Código fuente (common, core, storage, import, readers, terminal, tui, app, platform)
tests/              Pruebas unitarias, de integración, de rendimiento y fixtures
docs/               Documentación de arquitectura, formatos, base de datos y uso
scripts/            Scripts de compilación y generación de fixtures
packaging/          Empaquetado para Windows y Linux
third_party/        Dependencias de terceros (amalgamación de SQLite)
```

## Datos del usuario

- Windows: `%LOCALAPPDATA%\MiLectorC\`
- Linux: `~/.local/share/milector/`

La base de datos es `library.sqlite3`; los documentos se guardan en `books/` y
las copias de seguridad en `backups/`.

Además se crea una **carpeta de entrada** en Documentos donde puedes dejar tus
archivos para importarlos:

- Windows: `%USERPROFILE%\Documents\MiLectorC\Biblioteca`
- Linux: `~/Documents/MiLectorC/Biblioteca`

En el TUI, la opción de importar parte de esa carpeta, reconoce los documentos
compatibles y permite elegir uno o varios (p. ej. `1,3 5-7` o `a`). La ruta
puede editarse con las flechas. Detalles en
[docs/installation.md](docs/installation.md).

## Licencia

Copyright (C) 2026 Thomas Hamer.

Este proyecto se distribuye bajo la **GNU General Public License v3.0** (ver
[LICENSE](LICENSE)): se puede usar, estudiar, modificar y redistribuir, y las
versiones modificadas que se publiquen deben conservar la misma licencia.

SQLite, incluido en `third_party/`, es de dominio público.
