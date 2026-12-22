# Arquitectura de MiLectorC

MiLectorC se divide en cuatro capas (SDD sección 4):

1. **Interfaces** — `src/app` (CLI) y `src/tui` (terminal interactiva).
2. **Servicios** — `src/core` (biblioteca, progreso), `src/import`
   (importación), `src/storage` (persistencia).
3. **Motores de documentos** — `src/readers/*`, un módulo por formato.
4. **Persistencia y sistema** — SQLite (`third_party/sqlite`), archivos
   locales y operaciones de plataforma (`src/platform`).

Ninguna interfaz accede directamente a SQLite: ambas usan
`milector_library_*`.

## Flujo de lectura

```
main.c / tui.c
   └── milector_library_open
   └── milector_pager_run
          └── milector_reader_open(path)          (detecta el formato)
                 └── motor de formato (txt, md, epub, pdf, html, docx, odt, rtf)
                        └── milector_text_source (memoria o ventana)
          └── milector_layout_page (paginación adaptativa UTF-8)
          └── milector_library_progress_save (SQLite)
```

### Separación contenido / presentación

Cada motor produce **una fuente de bytes de texto** (`milector_text_source`) y,
cuando aplica, una lista de **capítulos** con su offset lógico. La capa de
presentación (`text_layout`) decide cómo repartir ese texto en la terminal.
Los archivos originales nunca se modifican.

- Formatos refluibles (TXT, MD, EPUB, HTML, DOCX, ODT, RTF): el texto se
  reflowa al ancho de la terminal.
- Formatos de páginas fijas (PDF): el lector marca `fixed_pages = 1` y cada
  página es un capítulo; la interfaz respeta las páginas del documento.

### Posición de lectura

La posición es lógica e independiente de la interfaz:

- Refluibles: offset dentro del texto extraído (`"12345"`).
- PDF: página (`"p:7"`).

Así, cambiar el tamaño de la terminal no altera el progreso.

## Propiedad de recursos

- La biblioteca abre rutas, SQLite y migraciones en una sola operación.
- Los motores reservan buffers con `malloc`/`strbuf` y los liberan al cerrar
  el lector (`milector_reader_free`).
- Los buffers temporales de importación viven en `tmp/` y se eliminan ante
  cualquier error.

## Extensibilidad

Añadir un formato nuevo supone:

1. Crear `src/readers/<formato>/<formato>.c` y su cabecera en
   `include/milector/<formato>.h` con una función `*_load(path, reader)`.
2. Registrar el formato en `milector_detect_format` (`src/common/format.c`).
3. Despacharlo en `milector_reader_open` (`src/readers/txt/txt_reader.c`).
4. Añadir la fuente a `CMakeLists.txt`.

La lógica de biblioteca, base de datos y progreso no cambia.
