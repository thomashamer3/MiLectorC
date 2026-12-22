#include "milector/database.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

/*
 * Esquema inicial (migracion v1). Se corresponde con la seccion 7 del SDD.
 * Se aplica dentro de una transaccion; no se recrea la base en cada inicio.
 */
static const char *const SCHEMA_V1 =
    "CREATE TABLE books ("
    "    id TEXT PRIMARY KEY,"
    "    title TEXT NOT NULL,"
    "    author TEXT,"
    "    description TEXT,"
    "    format TEXT NOT NULL,"
    "    relative_path TEXT NOT NULL UNIQUE,"
    "    original_name TEXT NOT NULL,"
    "    file_size INTEGER NOT NULL DEFAULT 0,"
    "    file_hash TEXT,"
    "    language TEXT,"
    "    imported_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
    "    last_opened_at TEXT,"
    "    status TEXT NOT NULL DEFAULT 'unread'"
    "        CHECK (status IN ('unread', 'reading', 'finished')),"
    "    is_favorite INTEGER NOT NULL DEFAULT 0"
    "        CHECK (is_favorite IN (0, 1))"
    ");"
    "CREATE INDEX idx_books_title ON books(title COLLATE NOCASE);"
    "CREATE INDEX idx_books_author ON books(author COLLATE NOCASE);"
    "CREATE INDEX idx_books_status ON books(status);"
    "CREATE INDEX idx_books_hash ON books(file_hash);"
    "CREATE TABLE reading_progress ("
    "    book_id TEXT PRIMARY KEY"
    "        REFERENCES books(id) ON DELETE CASCADE,"
    "    location TEXT,"
    "    progress_ratio REAL NOT NULL DEFAULT 0"
    "        CHECK (progress_ratio BETWEEN 0 AND 1),"
    "    reading_mode TEXT NOT NULL DEFAULT 'scroll'"
    "        CHECK (reading_mode IN ('scroll', 'paged')),"
    "    updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
    ");"
    "CREATE TABLE bookmarks ("
    "    id INTEGER PRIMARY KEY,"
    "    book_id TEXT NOT NULL"
    "        REFERENCES books(id) ON DELETE CASCADE,"
    "    location TEXT NOT NULL,"
    "    label TEXT,"
    "    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
    ");"
    "CREATE TABLE annotations ("
    "    id INTEGER PRIMARY KEY,"
    "    book_id TEXT NOT NULL"
    "        REFERENCES books(id) ON DELETE CASCADE,"
    "    location_start TEXT NOT NULL,"
    "    location_end TEXT,"
    "    selected_text TEXT,"
    "    note TEXT,"
    "    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,"
    "    updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
    ");"
    "CREATE TABLE collections ("
    "    id INTEGER PRIMARY KEY,"
    "    name TEXT NOT NULL UNIQUE,"
    "    description TEXT,"
    "    created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP"
    ");"
    "CREATE TABLE book_collections ("
    "    book_id TEXT NOT NULL"
    "        REFERENCES books(id) ON DELETE CASCADE,"
    "    collection_id INTEGER NOT NULL"
    "        REFERENCES collections(id) ON DELETE CASCADE,"
    "    PRIMARY KEY (book_id, collection_id)"
    ");"
    "CREATE TABLE reading_sessions ("
    "    id INTEGER PRIMARY KEY,"
    "    book_id TEXT NOT NULL"
    "        REFERENCES books(id) ON DELETE CASCADE,"
    "    started_at TEXT NOT NULL,"
    "    duration_seconds INTEGER NOT NULL DEFAULT 0"
    "        CHECK (duration_seconds >= 0)"
    ");";

/*
 * Migracion v2: indices para los ordenes mas habituales de la biblioteca.
 * Se usa IF NOT EXISTS para que sea idempotente sobre bases ya creadas.
 */
static const char *const SCHEMA_V2 =
    "CREATE INDEX IF NOT EXISTS idx_books_imported"
    "    ON books(imported_at);"
    "CREATE INDEX IF NOT EXISTS idx_books_last_opened"
    "    ON books(last_opened_at);";

/*
 * Migracion v3: identificador visible entero y reutilizable. Se anade la
 * columna code, se rellena para los documentos existentes y se indexa.
 */
static const char *const SCHEMA_V3 =
    "ALTER TABLE books ADD COLUMN code INTEGER;"
    "UPDATE books SET code = (SELECT COUNT(*) FROM books b"
    "    WHERE b.rowid <= books.rowid);"
    "CREATE UNIQUE INDEX IF NOT EXISTS idx_books_code ON books(code);";

/* Columnas comunes en todas las consultas de lectura de books. */
#define BOOK_COLUMNS                                                          \
    "id, title, author, format, relative_path, original_name, file_size,"     \
    " status, is_favorite, file_hash, code"

static int exec_simple(sqlite3 *handle, const char *sql)
{
    return sqlite3_exec(handle, sql, NULL, NULL, NULL) == SQLITE_OK ? 0 : -1;
}

static int query_int(sqlite3 *handle, const char *sql, int fallback)
{
    sqlite3_stmt *stmt = NULL;
    int value = fallback;

    if (sqlite3_prepare_v2(handle, sql, -1, &stmt, NULL) == SQLITE_OK)
    {
        if (sqlite3_step(stmt) == SQLITE_ROW)
        {
            value = sqlite3_column_int(stmt, 0);
        }
    }
    sqlite3_finalize(stmt);
    return value;
}

static void copy_column(sqlite3_stmt *stmt, int index, char *out, size_t size)
{
    const unsigned char *text = sqlite3_column_text(stmt, index);
    if (text == NULL)
    {
        out[0] = '\0';
        return;
    }
    size_t len = (size_t)sqlite3_column_bytes(stmt, index);
    if (len >= size)
    {
        len = size - 1;
    }
    memcpy(out, text, len);
    out[len] = '\0';
}

static void book_from_row(sqlite3_stmt *stmt, milector_book *book)
{
    memset(book, 0, sizeof *book);
    copy_column(stmt, 0, book->id, sizeof book->id);
    copy_column(stmt, 1, book->title, sizeof book->title);
    copy_column(stmt, 2, book->author, sizeof book->author);
    copy_column(stmt, 3, book->format, sizeof book->format);
    copy_column(stmt, 4, book->relative_path, sizeof book->relative_path);
    copy_column(stmt, 5, book->original_name, sizeof book->original_name);
    book->file_size = sqlite3_column_int64(stmt, 6);
    book->status = milector_book_status_from_string(
                       (const char *)sqlite3_column_text(stmt, 7));
    book->is_favorite = sqlite3_column_int(stmt, 8);
    copy_column(stmt, 9, book->file_hash, sizeof book->file_hash);
    book->code = sqlite3_column_int64(stmt, 10);
}

milector_error milector_db_open(milector_database *db, const char *path)
{
    if (db == NULL || path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    memset(db, 0, sizeof *db);

    if (strlen(path) >= sizeof db->path)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE;
    if (sqlite3_open_v2(path, &db->handle, flags, NULL) != SQLITE_OK)
    {
        if (db->handle != NULL)
        {
            sqlite3_close(db->handle);
            db->handle = NULL;
        }
        return MILECTOR_ERR_DB_OPEN;
    }

    sqlite3_busy_timeout(db->handle, 5000);
    exec_simple(db->handle, "PRAGMA foreign_keys = ON;");
    exec_simple(db->handle, "PRAGMA journal_mode = WAL;");
    /*
     * Con WAL, synchronous NORMAL es seguro frente a fallos de la aplicacion
     * y reduce las sincronizaciones a disco por transaccion (seccion 10).
     */
    exec_simple(db->handle, "PRAGMA synchronous = NORMAL;");

    memcpy(db->path, path, strlen(path) + 1);
    return MILECTOR_OK;
}

void milector_db_close(milector_database *db)
{
    if (db == NULL || db->handle == NULL)
    {
        return;
    }
    sqlite3_close(db->handle);
    db->handle = NULL;
}

int milector_db_schema_version(milector_database *db)
{
    if (db == NULL || db->handle == NULL)
    {
        return 0;
    }
    return query_int(db->handle, "PRAGMA user_version;", 0);
}

milector_error milector_db_backup(milector_database *db, const char *dest_path)
{
    if (db == NULL || db->handle == NULL || dest_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3 *dest = NULL;
    if (sqlite3_open_v2(dest_path, &dest,
                        SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE,
                        NULL) != SQLITE_OK)
    {
        if (dest != NULL)
        {
            sqlite3_close(dest);
        }
        return MILECTOR_ERR_IO;
    }

    milector_error err = MILECTOR_OK;
    sqlite3_backup *backup = sqlite3_backup_init(dest, "main", db->handle,
                             "main");
    if (backup == NULL)
    {
        err = MILECTOR_ERR_DB_QUERY;
    }
    else
    {
        int rc = sqlite3_backup_step(backup, -1);
        if (rc != SQLITE_DONE)
        {
            err = MILECTOR_ERR_DB_QUERY;
        }
        if (sqlite3_backup_finish(backup) != SQLITE_OK && err == MILECTOR_OK)
        {
            err = MILECTOR_ERR_DB_QUERY;
        }
    }

    if (sqlite3_close(dest) != SQLITE_OK && err == MILECTOR_OK)
    {
        err = MILECTOR_ERR_IO;
    }
    if (err != MILECTOR_OK)
    {
        remove(dest_path);
    }
    return err;
}

milector_error milector_db_restore(milector_database *db, const char *src_path)
{
    if (db == NULL || db->handle == NULL || src_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3 *source = NULL;
    if (sqlite3_open_v2(src_path, &source, SQLITE_OPEN_READONLY, NULL) !=
            SQLITE_OK)
    {
        if (source != NULL)
        {
            sqlite3_close(source);
        }
        return MILECTOR_ERR_NOT_FOUND;
    }

    milector_error err = MILECTOR_OK;
    sqlite3_backup *backup = sqlite3_backup_init(db->handle, "main", source,
                             "main");
    if (backup == NULL)
    {
        err = MILECTOR_ERR_DB_QUERY;
    }
    else
    {
        int rc;
        do
        {
            rc = sqlite3_backup_step(backup, 512);
        }
        while (rc == SQLITE_OK || rc == SQLITE_BUSY);
        if (rc != SQLITE_DONE)
        {
            err = MILECTOR_ERR_DB_QUERY;
        }
        if (sqlite3_backup_finish(backup) != SQLITE_OK && err == MILECTOR_OK)
        {
            err = MILECTOR_ERR_DB_QUERY;
        }
    }

    sqlite3_close(source);
    return err;
}

milector_error milector_db_migrate(milector_database *db)
{
    if (db == NULL || db->handle == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3 *handle = db->handle;

    int version = milector_db_schema_version(db);
    if (version >= MILECTOR_SCHEMA_VERSION)
    {
        return MILECTOR_OK;
    }

    if (exec_simple(handle, "BEGIN;") != 0)
    {
        return MILECTOR_ERR_MIGRATION;
    }

    if (version < 1 && exec_simple(handle, SCHEMA_V1) != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_MIGRATION;
    }

    if (version < 2 && exec_simple(handle, SCHEMA_V2) != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_MIGRATION;
    }

    if (version < 3 && exec_simple(handle, SCHEMA_V3) != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_MIGRATION;
    }

    char pragma[64];
    snprintf(pragma, sizeof pragma, "PRAGMA user_version = %d;",
             MILECTOR_SCHEMA_VERSION);
    if (exec_simple(handle, pragma) != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_MIGRATION;
    }

    if (exec_simple(handle, "COMMIT;") != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_MIGRATION;
    }

    return MILECTOR_OK;
}

milector_error milector_db_count_books(milector_database *db,
                                       long long *out_count)
{
    if (db == NULL || db->handle == NULL || out_count == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    milector_error err = MILECTOR_ERR_DB_QUERY;

    if (sqlite3_prepare_v2(db->handle, "SELECT COUNT(*) FROM books;", -1,
                           &stmt, NULL) == SQLITE_OK &&
            sqlite3_step(stmt) == SQLITE_ROW)
    {
        *out_count = sqlite3_column_int64(stmt, 0);
        err = MILECTOR_OK;
    }

    sqlite3_finalize(stmt);
    return err;
}

static milector_error run_query(sqlite3 *handle, const char *sql,
                                const char *param,
                                milector_book_callback callback,
                                void *user_data)
{
    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(handle, sql, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    if (param != NULL)
    {
        sqlite3_bind_text(stmt, 1, param, -1, SQLITE_TRANSIENT);
    }

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_book book;
        book_from_row(stmt, &book);
        callback(&book, user_data);
    }

    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_list_books(milector_database *db,
                                      milector_book_callback callback,
                                      void *user_data)
{
    if (db == NULL || db->handle == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT " BOOK_COLUMNS " FROM books ORDER BY title COLLATE NOCASE;";

    return run_query(db->handle, SQL, NULL, callback, user_data);
}

milector_error milector_db_search_books(milector_database *db,
                                        const char *query,
                                        milector_book_callback callback,
                                        void *user_data)
{
    if (db == NULL || db->handle == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT " BOOK_COLUMNS " FROM books"
        " WHERE title LIKE ?1 COLLATE NOCASE"
        "    OR author LIKE ?1 COLLATE NOCASE"
        "    OR original_name LIKE ?1 COLLATE NOCASE"
        " ORDER BY title COLLATE NOCASE;";

    char pattern[MILECTOR_BOOK_TITLE_MAX + 2];
    snprintf(pattern, sizeof pattern, "%%%s%%",
             query != NULL ? query : "");

    return run_query(db->handle, SQL, pattern, callback, user_data);
}

milector_error milector_db_get_book(milector_database *db, const char *id,
                                    milector_book *out_book)
{
    if (db == NULL || db->handle == NULL || id == NULL || out_book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT " BOOK_COLUMNS " FROM books WHERE id = ?1 LIMIT 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    milector_error err = MILECTOR_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        book_from_row(stmt, out_book);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

milector_error milector_db_next_book_code(milector_database *db,
        long long *out_code)
{
    if (db == NULL || db->handle == NULL || out_code == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    /* Menor entero positivo no usado: reutiliza identificadores liberados. */
    static const char *const SQL =
        "SELECT COALESCE(MIN(candidate.n), 1) FROM ("
        "  SELECT 1 AS n UNION ALL SELECT code + 1 FROM books"
        "  WHERE code IS NOT NULL) AS candidate"
        " WHERE candidate.n NOT IN"
        "   (SELECT code FROM books WHERE code IS NOT NULL);";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    milector_error err = MILECTOR_ERR_DB_QUERY;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        *out_code = sqlite3_column_int64(stmt, 0);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

milector_error milector_db_get_book_by_code(milector_database *db,
        long long code,
        milector_book *out_book)
{
    if (db == NULL || db->handle == NULL || out_book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT " BOOK_COLUMNS " FROM books WHERE code = ?1 LIMIT 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_int64(stmt, 1, code);
    milector_error err = MILECTOR_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        book_from_row(stmt, out_book);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

milector_error milector_db_find_duplicate(milector_database *db,
        const char *file_hash,
        long long file_size,
        milector_book *out_book)
{
    if (db == NULL || db->handle == NULL || file_hash == NULL ||
            file_hash[0] == '\0' || out_book == NULL)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    static const char *const SQL =
        "SELECT " BOOK_COLUMNS " FROM books"
        " WHERE file_hash = ?1 AND file_size = ?2 LIMIT 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, file_hash, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, file_size);

    milector_error err = MILECTOR_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        book_from_row(stmt, out_book);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

static void bind_text_or_null(sqlite3_stmt *stmt, int index, const char *text)
{
    if (text != NULL && text[0] != '\0')
    {
        sqlite3_bind_text(stmt, index, text, -1, SQLITE_TRANSIENT);
    }
    else
    {
        sqlite3_bind_null(stmt, index);
    }
}

milector_error milector_db_insert_book(milector_database *db,
                                       const milector_book *book)
{
    if (db == NULL || db->handle == NULL || book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "INSERT INTO books (id, code, title, author, format, relative_path,"
        "                   original_name, file_size, file_hash, status,"
        "                   is_favorite)"
        " VALUES (?1, ?2, ?3, ?4, ?5, ?6, ?7, ?8, ?9, ?10, ?11);";

    sqlite3 *handle = db->handle;

    if (exec_simple(handle, "BEGIN;") != 0)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    long long code = book->code;
    if (code <= 0 &&
            milector_db_next_book_code(db, &code) != MILECTOR_OK)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, book->id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, code);
    sqlite3_bind_text(stmt, 3, book->title, -1, SQLITE_TRANSIENT);
    bind_text_or_null(stmt, 4, book->author);
    sqlite3_bind_text(stmt, 5, book->format, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 6, book->relative_path, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 7, book->original_name, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 8, book->file_size);
    bind_text_or_null(stmt, 9, book->file_hash);
    sqlite3_bind_text(stmt, 10, milector_book_status_to_string(book->status),
                      -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 11, book->is_favorite ? 1 : 0);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_DB_QUERY;
    }

    if (exec_simple(handle, "COMMIT;") != 0)
    {
        exec_simple(handle, "ROLLBACK;");
        return MILECTOR_ERR_DB_QUERY;
    }

    return MILECTOR_OK;
}

milector_error milector_db_delete_book(milector_database *db, const char *id)
{
    if (db == NULL || db->handle == NULL || id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, "DELETE FROM books WHERE id = ?1;", -1,
                           &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (sqlite3_changes(db->handle) == 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return MILECTOR_OK;
}

milector_error milector_db_get_progress(milector_database *db,
                                        const char *book_id,
                                        char *location, size_t location_size,
                                        double *ratio, char *reading_mode,
                                        size_t mode_size)
{
    if (db == NULL || db->handle == NULL || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT location, progress_ratio, reading_mode"
        "  FROM reading_progress WHERE book_id = ?1 LIMIT 1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);

    milector_error err = MILECTOR_ERR_NOT_FOUND;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        if (location != NULL && location_size > 0)
        {
            copy_column(stmt, 0, location, location_size);
        }
        if (reading_mode != NULL && mode_size > 0)
        {
            copy_column(stmt, 2, reading_mode, mode_size);
        }
        if (ratio != NULL)
        {
            *ratio = sqlite3_column_double(stmt, 1);
        }
        err = MILECTOR_OK;
    }

    sqlite3_finalize(stmt);
    return err;
}

milector_error milector_db_set_progress(milector_database *db,
                                        const char *book_id,
                                        const char *location, double ratio,
                                        const char *reading_mode)
{
    if (db == NULL || db->handle == NULL || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "INSERT INTO reading_progress"
        "    (book_id, location, progress_ratio, reading_mode, updated_at)"
        " VALUES (?1, ?2, ?3, ?4, CURRENT_TIMESTAMP)"
        " ON CONFLICT(book_id) DO UPDATE SET"
        "    location = excluded.location,"
        "    progress_ratio = excluded.progress_ratio,"
        "    reading_mode = excluded.reading_mode,"
        "    updated_at = CURRENT_TIMESTAMP;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    bind_text_or_null(stmt, 2, location);
    sqlite3_bind_double(stmt, 3, ratio);
    sqlite3_bind_text(stmt, 4,
                      reading_mode != NULL ? reading_mode : "scroll", -1,
                      SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_set_status(milector_database *db, const char *id,
                                      const char *status)
{
    if (db == NULL || db->handle == NULL || id == NULL || status == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "UPDATE books SET status = ?2, last_opened_at = CURRENT_TIMESTAMP"
        " WHERE id = ?1;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, status, -1, SQLITE_TRANSIENT);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (sqlite3_changes(db->handle) == 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return MILECTOR_OK;
}

/* --------------------------- Colecciones --------------------------- */

milector_error milector_db_create_collection(milector_database *db,
        const char *name,
        const char *description,
        long long *out_id)
{
    if (db == NULL || db->handle == NULL || name == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "INSERT INTO collections (name, description) VALUES (?1, ?2);";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    bind_text_or_null(stmt, 1, name);
    bind_text_or_null(stmt, 2, description);

    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);

    if (rc == SQLITE_CONSTRAINT)
    {
        return MILECTOR_ERR_ALREADY_EXISTS;
    }
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (out_id != NULL)
    {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    return MILECTOR_OK;
}

milector_error milector_db_list_collections(milector_database *db,
        milector_collection_callback cb,
        void *user_data)
{
    if (db == NULL || db->handle == NULL || cb == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "SELECT id, name, description FROM collections"
        " ORDER BY name COLLATE NOCASE;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_collection collection;
        memset(&collection, 0, sizeof collection);
        collection.id = sqlite3_column_int64(stmt, 0);
        copy_column(stmt, 1, collection.name, sizeof collection.name);
        copy_column(stmt, 2, collection.description,
                    sizeof collection.description);
        cb(&collection, user_data);
    }

    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_delete_collection(milector_database *db,
        long long collection_id)
{
    if (db == NULL || db->handle == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "DELETE FROM collections WHERE id = ?1;", -1, &stmt,
                           NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (sqlite3_changes(db->handle) == 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return MILECTOR_OK;
}

milector_error milector_db_add_book_to_collection(milector_database *db,
        long long collection_id,
        const char *book_id)
{
    if (db == NULL || db->handle == NULL || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "INSERT OR IGNORE INTO book_collections (book_id, collection_id)"
        " VALUES (?1, ?2);";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, collection_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_CONSTRAINT)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_remove_book_from_collection(
    milector_database *db, long long collection_id, const char *book_id)
{
    if (db == NULL || db->handle == NULL || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    static const char *const SQL =
        "DELETE FROM book_collections"
        " WHERE book_id = ?1 AND collection_id = ?2;";

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, SQL, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 2, collection_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (sqlite3_changes(db->handle) == 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return MILECTOR_OK;
}

milector_error milector_db_count_collection_books(milector_database *db,
        long long collection_id,
        long long *out_count)
{
    if (db == NULL || db->handle == NULL || out_count == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "SELECT COUNT(*) FROM book_collections"
                           " WHERE collection_id = ?1;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_int64(stmt, 1, collection_id);
    milector_error err = MILECTOR_ERR_DB_QUERY;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        *out_count = sqlite3_column_int64(stmt, 0);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}

milector_error milector_db_set_favorite(milector_database *db,
                                        const char *id, int favorite)
{
    if (db == NULL || db->handle == NULL || id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "UPDATE books SET is_favorite = ?2 WHERE id = ?1;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int(stmt, 2, favorite ? 1 : 0);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (sqlite3_changes(db->handle) == 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return MILECTOR_OK;
}

/* ---------------------------- Consultas ---------------------------- */

static const char *sort_column(milector_sort_field field)
{
    switch (field)
    {
    case MILECTOR_SORT_AUTHOR:
        return "author COLLATE NOCASE";
    case MILECTOR_SORT_IMPORTED:
        return "imported_at";
    case MILECTOR_SORT_LAST_OPENED:
        return "last_opened_at";
    case MILECTOR_SORT_STATUS:
        return "status";
    case MILECTOR_SORT_STATUS_GROUP:
        return "CASE status WHEN 'reading' THEN 0 WHEN 'finished' THEN 1"
               " ELSE 2 END, code";
    case MILECTOR_SORT_TITLE:
    default:
        return "title COLLATE NOCASE";
    }
}

static void append_sql(char *buffer, size_t size, size_t *used,
                       const char *format, ...)
{
    if (*used >= size)
    {
        return;
    }
    va_list args;
    va_start(args, format);
    int written = vsnprintf(buffer + *used, size - *used, format, args);
    va_end(args);
    if (written < 0)
    {
        *used = size;
        return;
    }
    *used += (size_t)written;
    if (*used > size)
    {
        *used = size;
    }
}

milector_error milector_db_query_books(milector_database *db,
                                       const milector_book_query *query,
                                       milector_book_callback callback,
                                       void *user_data)
{
    if (db == NULL || db->handle == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    char sql[1024];
    size_t used = 0;

    struct
    {
        int is_text;
        const char *text;
        long long number;
    } binds[6];
    int bind_count = 0;
    char pattern[MILECTOR_BOOK_TITLE_MAX + 2];
    int has_where = 0;

    append_sql(sql, sizeof sql, &used, "SELECT " BOOK_COLUMNS " FROM books");

    if (query != NULL)
    {
        if (query->text != NULL && query->text[0] != '\0')
        {
            snprintf(pattern, sizeof pattern, "%%%s%%", query->text);
            append_sql(sql, sizeof sql, &used,
                       "%s (title LIKE ?%d COLLATE NOCASE"
                       " OR author LIKE ?%d COLLATE NOCASE"
                       " OR original_name LIKE ?%d COLLATE NOCASE)",
                       has_where ? " AND" : " WHERE", bind_count + 1,
                       bind_count + 1, bind_count + 1);
            binds[bind_count].is_text = 1;
            binds[bind_count].text = pattern;
            binds[bind_count].number = 0;
            bind_count++;
            has_where = 1;
        }
        if (query->format != NULL && query->format[0] != '\0')
        {
            append_sql(sql, sizeof sql, &used, "%s format = ?%d",
                       has_where ? " AND" : " WHERE", bind_count + 1);
            binds[bind_count].is_text = 1;
            binds[bind_count].text = query->format;
            binds[bind_count].number = 0;
            bind_count++;
            has_where = 1;
        }
        if (query->status != NULL && query->status[0] != '\0')
        {
            append_sql(sql, sizeof sql, &used, "%s status = ?%d",
                       has_where ? " AND" : " WHERE", bind_count + 1);
            binds[bind_count].is_text = 1;
            binds[bind_count].text = query->status;
            binds[bind_count].number = 0;
            bind_count++;
            has_where = 1;
        }
        if (query->favorite_only)
        {
            append_sql(sql, sizeof sql, &used, "%s is_favorite = 1",
                       has_where ? " AND" : " WHERE");
            has_where = 1;
        }
        if (query->collection_id > 0)
        {
            append_sql(sql, sizeof sql, &used,
                       "%s id IN (SELECT book_id FROM book_collections"
                       " WHERE collection_id = ?%d)",
                       has_where ? " AND" : " WHERE", bind_count + 1);
            binds[bind_count].is_text = 0;
            binds[bind_count].text = NULL;
            binds[bind_count].number = query->collection_id;
            bind_count++;
            has_where = 1;
        }

        append_sql(sql, sizeof sql, &used, " ORDER BY %s%s;",
                   sort_column(query->sort),
                   query->descending ? " DESC" : " ASC");
    }
    else
    {
        append_sql(sql, sizeof sql, &used,
                   " ORDER BY title COLLATE NOCASE ASC;");
    }

    if (used >= sizeof sql)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, sql, -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }

    for (int i = 0; i < bind_count; ++i)
    {
        if (binds[i].is_text)
        {
            sqlite3_bind_text(stmt, i + 1, binds[i].text, -1, SQLITE_TRANSIENT);
        }
        else
        {
            sqlite3_bind_int64(stmt, i + 1, binds[i].number);
        }
    }

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_book book;
        book_from_row(stmt, &book);
        callback(&book, user_data);
    }

    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

/* --------------------------- Marcadores --------------------------- */

milector_error milector_db_add_bookmark(milector_database *db,
                                        const char *book_id,
                                        const char *location,
                                        const char *label,
                                        long long *out_id)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            location == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "INSERT INTO bookmarks (book_id, location, label)"
                           " VALUES (?1, ?2, ?3);",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, location, -1, SQLITE_TRANSIENT);
    if (label != NULL && label[0] != '\0')
    {
        sqlite3_bind_text(stmt, 3, label, -1, SQLITE_TRANSIENT);
    }
    else
    {
        sqlite3_bind_null(stmt, 3);
    }
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_CONSTRAINT)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (out_id != NULL)
    {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    return MILECTOR_OK;
}

milector_error milector_db_list_bookmarks(milector_database *db,
        const char *book_id,
        milector_bookmark_callback callback,
        void *user_data)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "SELECT id, book_id, location, IFNULL(label, ''),"
                           " IFNULL(created_at, '') FROM bookmarks"
                           " WHERE book_id = ?1 ORDER BY id;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_bookmark bookmark;
        memset(&bookmark, 0, sizeof bookmark);
        bookmark.id = sqlite3_column_int64(stmt, 0);
        copy_column(stmt, 1, bookmark.book_id, sizeof bookmark.book_id);
        copy_column(stmt, 2, bookmark.location, sizeof bookmark.location);
        copy_column(stmt, 3, bookmark.label, sizeof bookmark.label);
        copy_column(stmt, 4, bookmark.created_at, sizeof bookmark.created_at);
        callback(&bookmark, user_data);
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_delete_bookmark(milector_database *db,
        long long bookmark_id)
{
    if (db == NULL || db->handle == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle, "DELETE FROM bookmarks WHERE id = ?1;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_int64(stmt, 1, bookmark_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    return sqlite3_changes(db->handle) == 0 ? MILECTOR_ERR_NOT_FOUND
           : MILECTOR_OK;
}

/* ---------------------------- Notas ------------------------------- */

milector_error milector_db_add_annotation(milector_database *db,
        const char *book_id,
        const char *location,
        const char *note,
        long long *out_id)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            location == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "INSERT INTO annotations"
                           " (book_id, location_start, note)"
                           " VALUES (?1, ?2, ?3);",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, location, -1, SQLITE_TRANSIENT);
    if (note != NULL && note[0] != '\0')
    {
        sqlite3_bind_text(stmt, 3, note, -1, SQLITE_TRANSIENT);
    }
    else
    {
        sqlite3_bind_null(stmt, 3);
    }
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_CONSTRAINT)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (out_id != NULL)
    {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    return MILECTOR_OK;
}

milector_error milector_db_list_annotations(
    milector_database *db, const char *book_id,
    milector_annotation_callback callback, void *user_data)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "SELECT id, book_id, location_start,"
                           " IFNULL(note, ''), IFNULL(created_at, '')"
                           " FROM annotations WHERE book_id = ?1 ORDER BY id;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_annotation annotation;
        memset(&annotation, 0, sizeof annotation);
        annotation.id = sqlite3_column_int64(stmt, 0);
        copy_column(stmt, 1, annotation.book_id, sizeof annotation.book_id);
        copy_column(stmt, 2, annotation.location, sizeof annotation.location);
        copy_column(stmt, 3, annotation.note, sizeof annotation.note);
        copy_column(stmt, 4, annotation.created_at,
                    sizeof annotation.created_at);
        callback(&annotation, user_data);
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_delete_annotation(milector_database *db,
        long long annotation_id)
{
    if (db == NULL || db->handle == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "DELETE FROM annotations WHERE id = ?1;", -1, &stmt,
                           NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_int64(stmt, 1, annotation_id);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    return sqlite3_changes(db->handle) == 0 ? MILECTOR_ERR_NOT_FOUND
           : MILECTOR_OK;
}

/* -------------------------- Estadisticas -------------------------- */

milector_error milector_db_add_session(milector_database *db,
                                       const char *book_id,
                                       const char *started_at,
                                       long long duration_seconds,
                                       long long *out_id)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            started_at == NULL || duration_seconds < 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "INSERT INTO reading_sessions"
                           " (book_id, started_at, duration_seconds)"
                           " VALUES (?1, ?2, ?3);",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, started_at, -1, SQLITE_TRANSIENT);
    sqlite3_bind_int64(stmt, 3, duration_seconds);
    int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc == SQLITE_CONSTRAINT)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    if (rc != SQLITE_DONE)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    if (out_id != NULL)
    {
        *out_id = sqlite3_last_insert_rowid(db->handle);
    }
    return MILECTOR_OK;
}

milector_error milector_db_list_sessions(milector_database *db,
        const char *book_id,
        milector_session_callback callback,
        void *user_data)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "SELECT id, book_id, IFNULL(started_at, ''),"
                           " duration_seconds FROM reading_sessions"
                           " WHERE book_id = ?1 ORDER BY id;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);

    int rc;
    while ((rc = sqlite3_step(stmt)) == SQLITE_ROW)
    {
        milector_reading_session session;
        memset(&session, 0, sizeof session);
        session.id = sqlite3_column_int64(stmt, 0);
        copy_column(stmt, 1, session.book_id, sizeof session.book_id);
        copy_column(stmt, 2, session.started_at, sizeof session.started_at);
        session.duration_seconds = sqlite3_column_int64(stmt, 3);
        callback(&session, user_data);
    }
    sqlite3_finalize(stmt);
    return rc == SQLITE_DONE ? MILECTOR_OK : MILECTOR_ERR_DB_QUERY;
}

milector_error milector_db_total_reading_seconds(milector_database *db,
        const char *book_id,
        long long *out_seconds)
{
    if (db == NULL || db->handle == NULL || book_id == NULL ||
            out_seconds == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    sqlite3_stmt *stmt = NULL;
    if (sqlite3_prepare_v2(db->handle,
                           "SELECT IFNULL(SUM(duration_seconds), 0)"
                           " FROM reading_sessions WHERE book_id = ?1;",
                           -1, &stmt, NULL) != SQLITE_OK)
    {
        return MILECTOR_ERR_DB_QUERY;
    }
    sqlite3_bind_text(stmt, 1, book_id, -1, SQLITE_TRANSIENT);
    milector_error err = MILECTOR_ERR_DB_QUERY;
    if (sqlite3_step(stmt) == SQLITE_ROW)
    {
        *out_seconds = sqlite3_column_int64(stmt, 0);
        err = MILECTOR_OK;
    }
    sqlite3_finalize(stmt);
    return err;
}
