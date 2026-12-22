# Terceros

## SQLite

`sqlite/sqlite3.c` y `sqlite/sqlite3.h` son la **amalgamación** de SQLite
(dominio público). Se compilan como C11 y se enlazan como una biblioteca
estática (`sqlite3_amalg`).

Para actualizar:

1. Descarga la amalgamación desde <https://www.sqlite.org/download.html>.
2. Sustituye `sqlite/sqlite3.c` y `sqlite/sqlite3.h`.
3. Recompila y ejecuta `ctest`.

No se utilizan otras dependencias externas. Los motores de documentos (TXT,
Markdown, EPUB, PDF, HTML, DOCX, ODT, RTF) están implementados con la
biblioteca estándar de C.
