# Diseño de la base de datos

Motor: **SQLite** embebido (amalgamación en `third_party/sqlite/`).
Archivo: `library.sqlite3` dentro del directorio de datos del usuario.

Se usa **WAL**, claves foráneas activadas, consultas preparadas,
`PRAGMA synchronous = NORMAL` y **migraciones versionadas** en
`PRAGMA user_version`.

## Tablas

| Tabla | Contenido |
|---|---|
| `books` | Documentos importados y sus metadatos |
| `reading_progress` | Progreso independiente de la interfaz |
| `bookmarks` | Marcadores y etiquetas |
| `annotations` | Notas y resaltados |
| `collections` | Colecciones del usuario |
| `book_collections` | Relación muchos a muchos libro ↔ colección |
| `reading_sessions` | Sesiones de lectura para estadísticas |

El SQL de referencia está en `src/storage/database.c` (`SCHEMA_V1`).

## Migraciones

| Versión | Cambios |
|---|---|
| v1 | Esquema inicial completo (sección 7 del SDD) |
| v2 | Índices `idx_books_imported` y `idx_books_last_opened` |
| v3 | Columna `code` (ID visible entero, autoincremental y reutilizable) + índice `idx_books_code` |

`milector_db_migrate` aplica las migraciones pendientes dentro de una
transacción. **No** se recrea el esquema de forma destructiva en cada inicio.

## Identificador visible

Cada documento tiene dos identificadores:

- `id` (TEXT): identificador interno estable que usan las relaciones.
- `code` (INTEGER): **ID visible**, entero autoincremental y **reutilizable**.
  Es el número que muestra `list` y el que aceptan `read`, `show`, `remove`,
  `favorite`, `bookmarks`, `notes`, `sessions`, etc.

`milector_db_next_book_code` devuelve el menor entero positivo libre, de modo
que al eliminar un documento su número queda disponible para el siguiente.

## Índices

- `idx_books_title`, `idx_books_author` (`COLLATE NOCASE`).
- `idx_books_status`, `idx_books_hash`.
- `idx_books_imported`, `idx_books_last_opened`.

## Copias de seguridad

Se usan la API de backup online de SQLite (`sqlite3_backup_*`), no copias de
archivo:

- `milector_db_backup(db, dest)` — copia consistente hacia `dest`.
- `milector_db_restore(db, src)` — restaura desde `src` a la base abierta.

Sin la biblioteca de comandos CLI, desde la aplicación:
`milector backup [archivo]` y `milector restore <archivo>`.

## Eliminaciones

Las relaciones usan `ON DELETE CASCADE` sobre datos dependientes
(progreso, marcadores, notas, pertenencia a colecciones). **Nunca** se borra
el archivo original desde el que se importó; solo el archivo administrado por
MiLectorC, y únicamente al confirmar `milector remove`.
