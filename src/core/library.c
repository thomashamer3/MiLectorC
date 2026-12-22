#include "milector/library.h"

#include <stdio.h>
#include <string.h>
#include <time.h>

#include "milector/importer.h"

static milector_error finalize_open(milector_library *library)
{
    milector_error err = milector_paths_ensure_dirs(&library->paths);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    err = milector_db_open(&library->db, library->paths.db_path);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    err = milector_db_migrate(&library->db);
    if (err != MILECTOR_OK)
    {
        milector_db_close(&library->db);
        return err;
    }

    library->opened = 1;
    return MILECTOR_OK;
}

milector_error milector_library_open(milector_library *library)
{
    if (library == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    memset(library, 0, sizeof *library);

    milector_error err = milector_paths_resolve(&library->paths);
    if (err != MILECTOR_OK)
    {
        return err;
    }
    err = finalize_open(library);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    /* Crea, si es posible, la carpeta de entrada en Documentos. */
    char inbox[MILECTOR_PATH_MAX];
    (void)milector_paths_inbox_dir(inbox, sizeof inbox);
    return MILECTOR_OK;
}

milector_error milector_library_open_root(milector_library *library,
        const char *root)
{
    if (library == NULL || root == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    memset(library, 0, sizeof *library);

    milector_error err = milector_paths_from_root(&library->paths, root);
    if (err != MILECTOR_OK)
    {
        return err;
    }
    return finalize_open(library);
}

void milector_library_close(milector_library *library)
{
    if (library == NULL)
    {
        return;
    }
    milector_db_close(&library->db);
    library->opened = 0;
}

static int library_is_open(const milector_library *library)
{
    return library != NULL && library->opened && library->db.handle != NULL;
}

milector_error milector_library_import(milector_library *library,
                                       const char *source_path,
                                       milector_book *out_book)
{
    if (!library_is_open(library) || source_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_importer_import(&library->paths, &library->db,
                                    source_path, out_book);
}

milector_error milector_library_import_ex(milector_library *library,
        const char *source_path, int force,
        milector_book *out_book)
{
    if (!library_is_open(library) || source_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_importer_import_ex(&library->paths, &library->db,
                                       source_path, force, out_book);
}

milector_error milector_library_import_tree(milector_library *library,
        const char *path, int recursive,
        milector_import_callback callback,
        void *user_data,
        milector_import_stats *out_stats)
{
    if (!library_is_open(library) || path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_importer_import_tree(&library->paths, &library->db, path,
                                         recursive, callback, user_data,
                                         out_stats);
}

milector_error milector_library_list(milector_library *library,
                                     milector_book_callback callback,
                                     void *user_data)
{
    if (!library_is_open(library))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_list_books(&library->db, callback, user_data);
}

milector_error milector_library_search(milector_library *library,
                                       const char *query,
                                       milector_book_callback callback,
                                       void *user_data)
{
    if (!library_is_open(library) || query == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_search_books(&library->db, query, callback, user_data);
}

milector_error milector_library_count(milector_library *library,
                                      long long *out_count)
{
    if (!library_is_open(library) || out_count == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_count_books(&library->db, out_count);
}

milector_error milector_library_get(milector_library *library, const char *id,
                                    milector_book *out_book)
{
    if (!library_is_open(library) || id == NULL || out_book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_get_book(&library->db, id, out_book);
}

milector_error milector_library_get_by_code(milector_library *library,
        long long code,
        milector_book *out_book)
{
    if (!library_is_open(library) || out_book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_get_book_by_code(&library->db, code, out_book);
}

milector_error milector_library_progress_load(
    milector_library *library, const char *id,
    milector_reading_progress *out_progress)
{
    if (!library_is_open(library) || id == NULL || out_progress == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_progress_load(&library->db, id, out_progress);
}

milector_error milector_library_progress_save(milector_library *library,
        const char *id,
        const char *location,
        double ratio,
        const char *reading_mode)
{
    if (!library_is_open(library) || id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_progress_save(&library->db, id, location, ratio,
                                  reading_mode);
}

milector_error milector_library_set_status(milector_library *library,
        const char *id,
        const char *status)
{
    if (!library_is_open(library) || id == NULL || status == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_set_status(&library->db, id, status);
}

milector_error milector_library_remove(milector_library *library,
                                       const char *id)
{
    if (!library_is_open(library) || id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_book book;
    milector_error err = milector_db_get_book(&library->db, id, &book);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    err = milector_db_delete_book(&library->db, id);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    char abs_path[MILECTOR_PATH_MAX];
    if (milector_path_join(abs_path, sizeof abs_path, library->paths.root,
                           book.relative_path) != MILECTOR_OK)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    if (milector_platform_is_regular_file(abs_path) && remove(abs_path) != 0)
    {
        return MILECTOR_ERR_IO;
    }
    return MILECTOR_OK;
}

milector_error milector_library_query(milector_library *library,
                                      const milector_book_query *query,
                                      milector_book_callback callback,
                                      void *user_data)
{
    if (!library_is_open(library) || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_query_books(&library->db, query, callback, user_data);
}

milector_error milector_library_set_favorite(milector_library *library,
        const char *id, int favorite)
{
    if (!library_is_open(library) || id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_set_favorite(&library->db, id, favorite);
}

milector_error milector_library_collection_create(
    milector_library *library, const char *name, const char *description,
    long long *out_id)
{
    if (!library_is_open(library) || name == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_create_collection(&library->db, name, description,
                                         out_id);
}

milector_error milector_library_collection_list(
    milector_library *library, milector_collection_callback callback,
    void *user_data)
{
    if (!library_is_open(library) || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_list_collections(&library->db, callback, user_data);
}

milector_error milector_library_collection_delete(milector_library *library,
        long long collection_id)
{
    if (!library_is_open(library))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_delete_collection(&library->db, collection_id);
}

milector_error milector_library_collection_add(
    milector_library *library, long long collection_id, const char *book_id)
{
    if (!library_is_open(library) || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_add_book_to_collection(&library->db, collection_id,
            book_id);
}

milector_error milector_library_collection_remove(
    milector_library *library, long long collection_id, const char *book_id)
{
    if (!library_is_open(library) || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_remove_book_from_collection(&library->db, collection_id,
            book_id);
}

milector_error milector_library_backup(milector_library *library,
                                       const char *dest_path, char *out_path,
                                       size_t out_size)
{
    if (!library_is_open(library))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    char generated[MILECTOR_PATH_MAX];
    const char *dest = dest_path;
    if (dest == NULL)
    {
        time_t now = time(NULL);
        struct tm parts;
#if defined(_WIN32)
        localtime_s(&parts, &now);
#else
        localtime_r(&now, &parts);
#endif
        char name[80];
        snprintf(name, sizeof name,
                 "library-%04d%02d%02d-%02d%02d%02d.sqlite3",
                 parts.tm_year + 1900, parts.tm_mon + 1, parts.tm_mday,
                 parts.tm_hour, parts.tm_min, parts.tm_sec);
        if (milector_path_join(generated, sizeof generated,
                               library->paths.backups_dir, name) != MILECTOR_OK)
        {
            return MILECTOR_ERR_BUFFER_TOO_SMALL;
        }
        dest = generated;
    }

    milector_error err = milector_db_backup(&library->db, dest);
    if (err == MILECTOR_OK && out_path != NULL && out_size > 0)
    {
        snprintf(out_path, out_size, "%s", dest);
    }
    return err;
}

milector_error milector_library_restore(milector_library *library,
                                        const char *src_path)
{
    if (!library_is_open(library) || src_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    if (!milector_platform_is_regular_file(src_path))
    {
        return MILECTOR_ERR_NOT_FOUND;
    }
    return milector_db_restore(&library->db, src_path);
}

static void format_timestamp(char *out, size_t size)
{
    time_t now = time(NULL);
    struct tm parts;
#if defined(_WIN32)
    localtime_s(&parts, &now);
#else
    localtime_r(&now, &parts);
#endif
    if (strftime(out, size, "%Y-%m-%d %H:%M:%S", &parts) == 0)
    {
        out[0] = '\0';
    }
}

milector_error milector_library_add_bookmark(milector_library *library,
        const char *book_id,
        const char *location,
        const char *label,
        long long *out_id)
{
    if (!library_is_open(library) || book_id == NULL || location == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_add_bookmark(&library->db, book_id, location, label,
                                    out_id);
}

milector_error milector_library_list_bookmarks(
    milector_library *library, const char *book_id,
    milector_bookmark_callback callback, void *user_data)
{
    if (!library_is_open(library) || book_id == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_list_bookmarks(&library->db, book_id, callback,
                                      user_data);
}

milector_error milector_library_delete_bookmark(milector_library *library,
        long long bookmark_id)
{
    if (!library_is_open(library))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_delete_bookmark(&library->db, bookmark_id);
}

milector_error milector_library_add_annotation(milector_library *library,
        const char *book_id,
        const char *location,
        const char *note,
        long long *out_id)
{
    if (!library_is_open(library) || book_id == NULL || location == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_add_annotation(&library->db, book_id, location, note,
                                      out_id);
}

milector_error milector_library_list_annotations(
    milector_library *library, const char *book_id,
    milector_annotation_callback callback, void *user_data)
{
    if (!library_is_open(library) || book_id == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_list_annotations(&library->db, book_id, callback,
                                        user_data);
}

milector_error milector_library_delete_annotation(milector_library *library,
        long long annotation_id)
{
    if (!library_is_open(library))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_delete_annotation(&library->db, annotation_id);
}

milector_error milector_library_add_session(milector_library *library,
        const char *book_id,
        long long duration_seconds)
{
    if (!library_is_open(library) || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    if (duration_seconds <= 0)
    {
        return MILECTOR_OK;
    }
    char started_at[32];
    format_timestamp(started_at, sizeof started_at);
    return milector_db_add_session(&library->db, book_id, started_at,
                                   duration_seconds, NULL);
}

milector_error milector_library_list_sessions(
    milector_library *library, const char *book_id,
    milector_session_callback callback, void *user_data)
{
    if (!library_is_open(library) || book_id == NULL || callback == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_list_sessions(&library->db, book_id, callback,
                                     user_data);
}

milector_error milector_library_total_reading_seconds(
    milector_library *library, const char *book_id, long long *out_seconds)
{
    if (!library_is_open(library) || book_id == NULL || out_seconds == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_db_total_reading_seconds(&library->db, book_id,
            out_seconds);
}
