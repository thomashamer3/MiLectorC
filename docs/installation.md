# Instalación, uso y recuperación de datos

## Instalación

### Desde el código fuente

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
cmake --install build --prefix /usr/local   # Linux (ajusta el prefijo)
```

En Windows, `cmake --install` copia `milector.exe` y `milector-tui.exe` a
`bin\`. También puedes usar los paquetes generados:

```sh
cmake --build build --target package
```

- Windows: `MiLectorC-<version>-win64.zip`.
- Linux: `MiLectorC-<version>-Linux.tar.gz` y `.deb`.

Consulta `packaging/windows/` y `packaging/linux/`.

### Requisitos en tiempo de ejecución

Ninguno relevante: MiLectorC es un binario nativo. SQLite va integrado.

## Dónde se guardan los datos

Los datos **nunca** se guardan junto al ejecutable.

| Plataforma | Directorio de datos | Configuración |
|---|---|---|
| Windows | `%LOCALAPPDATA%\MiLectorC\` | `%APPDATA%\MiLectorC\` |
| Linux | `$XDG_DATA_HOME/milector/` (por defecto `~/.local/share/milector/`) | `$XDG_CONFIG_HOME/milector/` |

```
milector/
├── library.sqlite3     Base de datos principal
├── books/              Documentos administrados (subcarpetas por prefijo)
├── covers/             Portadas generadas
├── cache/              Caché de lectura
├── backups/            Copias de seguridad
├── logs/               Registros locales
└── tmp/                Importaciones temporales
```

Además se crea una **carpeta de entrada** en Documentos del usuario:

- Windows: `%USERPROFILE%\Documents\MiLectorC\Biblioteca`
- Linux: `~/Documents/MiLectorC/Biblioteca`

Coloca ahí tus archivos y usa la opción "Importar" del TUI: reconoce los
documentos compatibles de la carpeta y permite elegir uno o varios (por ejemplo
`1,3 5-7` o `a` para todos). La ruta se puede editar con las flechas
izquierda/derecha, Inicio y Fin.

Para respaldar todo, copia el directorio completo.

## Uso

```sh
milector init
milector import "./libro.epub" "./notas.md"
milector import "./biblioteca" -r
milector list --sort opened --desc
milector search "Cervantes"
milector read <book-id>
milector clear
milector-tui
```

Al reimportar un duplicado, la aplicación pregunta si quieres otra copia
(`-y` omite sin preguntar, `-f` importa siempre una copia). `milector-tui`
usa menús numerados y limpia la pantalla automáticamente tras cada acción,
de modo que no queda contenido residual.

Consultas útiles:

```sh
milector list --status unread --format pdf
milector list --favorite
milector collection-new "Ciencia ficcion"
milector collection-add 1 <book-id>
milector collection 1
```

## Recuperación de datos

### Copia de seguridad y restauración

```sh
milector backup                      # crea backups/library-<fecha>.sqlite3
milector backup D:\copias\mibib.sqlite3
milector restore D:\copias\mibib.sqlite3
```

La copia se realiza con la API de backup de SQLite, de modo que es
**consistente** aunque la aplicación esté en uso. La restauración reemplaza el
contenido de la base de datos.

> `restore` recupera la **base de datos** (metadatos, progreso, colecciones,
> marcadores). Los **archivos** de los libros viven en `books/`; para
> restaurarlos también, copia esa carpeta o el directorio de datos completo.

### Base de datos dañada

1. Cierra MiLectorC.
2. Renombra `library.sqlite3` (y sus `-wal`/`-shm`).
3. Ejecuta `milector restore <copia>` o vuelve a importar los documentos.

### Importaciones interrumpidas

La importación copia primero a `tmp/` y mueve después a `books/` de forma
atómica; ante cualquier error elimina los temporales. Si un corte de energía
deja archivos `*.part` en `tmp/`, puedes borrarlos: nunca aparecen como
documentos válidos en la biblioteca.

### Verificación

```sh
milector status      # esquema, rutas y número de documentos
milector list        # contenido de la biblioteca
```
