#include "milector/importer.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/format.h"
#include "milector/hash.h"
#include "milector/reader.h"

#define IMPORT_HEADER_SIZE 4096
#define IMPORT_BUFFER_SIZE 65536
#define IMPORT_DEFAULT_MAX_BYTES (2LL * 1024 * 1024 * 1024)

/*
 * Limite de tamano para una importacion. Es configurable mediante la variable
 * de entorno MILECTOR_MAX_IMPORT_BYTES; por defecto, 2 GiB (seccion 9 del SDD).
 */
static long long import_max_bytes(void)
{
    const char *env = getenv("MILECTOR_MAX_IMPORT_BYTES");
    if (env != NULL && env[0] != '\0')
    {
        char *end = NULL;
        long long value = strtoll(env, &end, 10);
        if (end != env && value > 0)
        {
            return value;
        }
    }
    return IMPORT_DEFAULT_MAX_BYTES;
}

/* Formatos cuyos motores aportan titulo/autor al importar. */
static int format_has_metadata(const char *format)
{
    static const char *const formats[] =
    {
        "epub", "pdf", "docx", "odt", "html", "md"
    };
    for (size_t i = 0; i < sizeof formats / sizeof formats[0]; ++i)
    {
        if (strcmp(format, formats[i]) == 0)
        {
            return 1;
        }
    }
    return 0;
}

static const char *path_basename(const char *path)
{
    const char *base = path;
    for (const char *p = path; *p != '\0'; ++p)
    {
        if (*p == '/' || *p == '\\')
        {
            base = p + 1;
        }
    }
    return base;
}

static int is_valid_ext_char(int c)
{
    return isalnum((unsigned char)c) != 0;
}

/* Separa el nombre en raiz (sin extension) y extension saneada. */
static void split_name(const char *base, char *stem, size_t stem_size,
                       char *ext, size_t ext_size)
{
    const char *dot = strrchr(base, '.');
    size_t base_len = strlen(base);

    if (dot != NULL && dot != base && dot[1] != '\0')
    {
        size_t stem_len = (size_t)(dot - base);
        if (stem_len >= stem_size)
        {
            stem_len = stem_size - 1;
        }
        memcpy(stem, base, stem_len);
        stem[stem_len] = '\0';

        const char *src = dot + 1;
        size_t out = 0;
        while (*src != '\0' && out + 1 < ext_size && out < 8)
        {
            if (is_valid_ext_char(*src))
            {
                ext[out++] = (char)tolower((unsigned char)*src);
            }
            ++src;
        }
        ext[out] = '\0';
        return;
    }

    size_t len = base_len < stem_size - 1 ? base_len : stem_size - 1;
    memcpy(stem, base, len);
    stem[len] = '\0';
    ext[0] = '\0';
}

static int copy_file(const char *from, const char *to)
{
    FILE *in = fopen(from, "rb");
    if (in == NULL)
    {
        return -1;
    }
    FILE *out = fopen(to, "wb");
    if (out == NULL)
    {
        fclose(in);
        return -1;
    }

    unsigned char buffer[IMPORT_BUFFER_SIZE];
    size_t read;
    int ok = 0;
    while ((read = fread(buffer, 1, sizeof buffer, in)) > 0)
    {
        if (fwrite(buffer, 1, read, out) != read)
        {
            ok = -1;
            break;
        }
    }
    if (ferror(in))
    {
        ok = -1;
    }
    if (fclose(out) != 0)
    {
        ok = -1;
    }
    fclose(in);

    if (ok != 0)
    {
        remove(to);
    }
    return ok;
}

static milector_error import_core(const milector_paths *paths,
                                  milector_database *db,
                                  const char *source_path, int force,
                                  milector_book *out_book)
{
    if (paths == NULL || db == NULL || source_path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    if (!milector_platform_is_regular_file(source_path))
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    FILE *source = fopen(source_path, "rb");
    if (source == NULL)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    char temp_token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(temp_token, sizeof temp_token, "temporal");

    char temp_path[MILECTOR_PATH_MAX];
    char temp_name[MILECTOR_BOOK_ID_MAX + 8];
    snprintf(temp_name, sizeof temp_name, "%s.part", temp_token);
    if (milector_path_join(temp_path, sizeof temp_path, paths->tmp_dir,
                           temp_name) != MILECTOR_OK)
    {
        fclose(source);
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    FILE *temp = fopen(temp_path, "wb");
    if (temp == NULL)
    {
        fclose(source);
        return MILECTOR_ERR_IO;
    }

    milector_hash hash;
    milector_hash_init(&hash);

    unsigned char header[IMPORT_HEADER_SIZE];
    size_t header_len = 0;
    unsigned char buffer[IMPORT_BUFFER_SIZE];
    long long total = 0;
    long long max_bytes = import_max_bytes();
    size_t read;
    milector_error result = MILECTOR_OK;

    while ((read = fread(buffer, 1, sizeof buffer, source)) > 0)
    {
        if (header_len < sizeof header)
        {
            size_t room = sizeof header - header_len;
            size_t take = read < room ? read : room;
            memcpy(header + header_len, buffer, take);
            header_len += take;
        }
        milector_hash_update(&hash, buffer, read);
        if (fwrite(buffer, 1, read, temp) != read)
        {
            result = MILECTOR_ERR_IO;
            break;
        }
        total += (long long)read;
        if (total > max_bytes)
        {
            result = MILECTOR_ERR_UNSUPPORTED;
            break;
        }
    }

    if (result == MILECTOR_OK && ferror(source))
    {
        result = MILECTOR_ERR_IO;
    }
    if (fclose(temp) != 0 && result == MILECTOR_OK)
    {
        result = MILECTOR_ERR_IO;
    }
    fclose(source);

    if (result != MILECTOR_OK)
    {
        remove(temp_path);
        return result;
    }

    const char *format = milector_detect_format(source_path, header, header_len);
    if (strcmp(format, "unknown") == 0)
    {
        format = "bin";
    }

    char hash_hex[MILECTOR_HASH_HEX_MAX];
    milector_hash_hex(&hash, hash_hex, sizeof hash_hex);

    /* Deteccion de duplicados por hash y tamano (salvo importacion forzada). */
    if (!force)
    {
        milector_book existing;
        milector_error dup = milector_db_find_duplicate(db, hash_hex, total,
                             &existing);
        if (dup == MILECTOR_OK)
        {
            remove(temp_path);
            if (out_book != NULL)
            {
                *out_book = existing;
            }
            return MILECTOR_ERR_ALREADY_EXISTS;
        }
        if (dup != MILECTOR_ERR_NOT_FOUND)
        {
            remove(temp_path);
            return dup;
        }
    }

    milector_book book;
    memset(&book, 0, sizeof book);
    milector_book_generate_id(book.id, sizeof book.id, hash_hex);
    long long code = 0;
    if (milector_db_next_book_code(db, &code) == MILECTOR_OK)
    {
        book.code = code;
    }

    const char *original_name = path_basename(source_path);
    char stem[MILECTOR_BOOK_TITLE_MAX];
    char ext[MILECTOR_BOOK_FORMAT_MAX];
    split_name(original_name, stem, sizeof stem, ext, sizeof ext);
    const char *canonical_ext = milector_format_extension(format);
    if (ext[0] == '\0' ||
            (canonical_ext != NULL && strcmp(canonical_ext, "bin") != 0 &&
             strcmp(ext, canonical_ext) != 0))
    {
        snprintf(ext, sizeof ext, "%s",
                 canonical_ext != NULL ? canonical_ext : "bin");
    }

    /* Ruta relativa: books/<xx>/<id>.<ext>. */
    char prefix[3] = { book.id[0], book.id[1], '\0' };
    char rel_dir[MILECTOR_PATH_MAX];
    char rel_path[MILECTOR_PATH_MAX];
    char file_name[MILECTOR_BOOK_ID_MAX + MILECTOR_BOOK_FORMAT_MAX];
    snprintf(file_name, sizeof file_name, "%s.%s", book.id, ext);

    if (milector_path_join(rel_dir, sizeof rel_dir, "books", prefix) !=
            MILECTOR_OK ||
            milector_path_join(rel_path, sizeof rel_path, rel_dir, file_name) !=
            MILECTOR_OK)
    {
        remove(temp_path);
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    char abs_dir[MILECTOR_PATH_MAX];
    char abs_path[MILECTOR_PATH_MAX];
    if (milector_path_join(abs_dir, sizeof abs_dir, paths->root, rel_dir) !=
            MILECTOR_OK ||
            milector_path_join(abs_path, sizeof abs_path, paths->root,
                               rel_path) != MILECTOR_OK)
    {
        remove(temp_path);
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    if (!milector_platform_is_dir(abs_dir) &&
            milector_platform_mkdir(abs_dir) != 0 &&
            !milector_platform_is_dir(abs_dir))
    {
        remove(temp_path);
        return MILECTOR_ERR_IO;
    }

    /* Movimiento atomico dentro de la biblioteca; copia de respaldo si falla. */
    if (rename(temp_path, abs_path) != 0)
    {
        if (copy_file(temp_path, abs_path) != 0)
        {
            remove(temp_path);
            return MILECTOR_ERR_IO;
        }
        remove(temp_path);
    }

    /* Verificacion de integridad de la copia administrada (seccion 9). */
    {
        milector_hash verify_hash;
        long long verify_size = 0;
        char verify_hex[MILECTOR_HASH_HEX_MAX];
        if (milector_hash_file(abs_path, &verify_hash, &verify_size) !=
                MILECTOR_OK ||
                verify_size != total)
        {
            remove(abs_path);
            return MILECTOR_ERR_IO;
        }
        milector_hash_hex(&verify_hash, verify_hex, sizeof verify_hex);
        if (strcmp(verify_hex, hash_hex) != 0)
        {
            remove(abs_path);
            return MILECTOR_ERR_IO;
        }
    }

    snprintf(book.title, sizeof book.title, "%s",
             stem[0] != '\0' ? stem : "Sin titulo");
    snprintf(book.format, sizeof book.format, "%s", format);
    snprintf(book.relative_path, sizeof book.relative_path, "%s", rel_path);
    snprintf(book.original_name, sizeof book.original_name, "%s",
             original_name);
    snprintf(book.file_hash, sizeof book.file_hash, "%s", hash_hex);
    book.file_size = total;
    book.status = MILECTOR_STATUS_UNREAD;
    book.is_favorite = 0;

    /* Extraccion de metadatos para formatos que los aportan. */
    if (format_has_metadata(format))
    {
        milector_reader *reader = NULL;
        if (milector_reader_open(abs_path, &reader) == MILECTOR_OK)
        {
            if (reader->title[0] != '\0')
            {
                snprintf(book.title, sizeof book.title, "%s", reader->title);
            }
            if (reader->author[0] != '\0')
            {
                snprintf(book.author, sizeof book.author, "%s", reader->author);
            }
            milector_reader_free(reader);
        }
    }

    milector_error insert = milector_db_insert_book(db, &book);
    if (insert != MILECTOR_OK)
    {
        remove(abs_path);
        return insert;
    }

    if (out_book != NULL)
    {
        *out_book = book;
    }
    return MILECTOR_OK;
}

milector_error milector_importer_import(const milector_paths *paths,
                                        milector_database *db,
                                        const char *source_path,
                                        milector_book *out_book)
{
    return import_core(paths, db, source_path, 0, out_book);
}

milector_error milector_importer_import_ex(const milector_paths *paths,
        milector_database *db,
        const char *source_path, int force,
        milector_book *out_book)
{
    return import_core(paths, db, source_path, force, out_book);
}

/* ---------------------- importacion por lotes ---------------------- */

typedef struct import_dir_ctx
{
    const milector_paths *paths;
    milector_database *db;
    const char *base;
    int recursive;
    milector_import_callback callback;
    void *user_data;
    milector_import_stats *stats;
} import_dir_ctx;

static int import_directory(const milector_paths *paths, milector_database *db,
                            const char *path, int recursive,
                            milector_import_callback callback, void *user_data,
                            milector_import_stats *stats);

static int import_dir_entry(const char *name, int is_dir, void *user_data)
{
    import_dir_ctx *ctx = user_data;

    if (name[0] == '.')
    {
        if (ctx->stats != NULL)
        {
            ctx->stats->skipped++;
        }
        return 0;
    }

    char full[MILECTOR_PATH_MAX];
    if (milector_path_join(full, sizeof full, ctx->base, name) != MILECTOR_OK)
    {
        if (ctx->stats != NULL)
        {
            ctx->stats->failed++;
        }
        return 0;
    }

    if (is_dir)
    {
        if (ctx->recursive)
        {
            import_directory(ctx->paths, ctx->db, full, ctx->recursive,
                             ctx->callback, ctx->user_data, ctx->stats);
        }
        return 0;
    }

    milector_book book;
    milector_error err = milector_importer_import(ctx->paths, ctx->db, full,
                         &book);
    if (err == MILECTOR_OK)
    {
        if (ctx->stats != NULL)
        {
            ctx->stats->imported++;
        }
        if (ctx->callback != NULL)
        {
            ctx->callback(full, &book, err, ctx->user_data);
        }
    }
    else if (err == MILECTOR_ERR_ALREADY_EXISTS)
    {
        if (ctx->stats != NULL)
        {
            ctx->stats->duplicates++;
        }
        if (ctx->callback != NULL)
        {
            ctx->callback(full, &book, err, ctx->user_data);
        }
    }
    else
    {
        if (ctx->stats != NULL)
        {
            ctx->stats->failed++;
        }
        if (ctx->callback != NULL)
        {
            ctx->callback(full, NULL, err, ctx->user_data);
        }
    }
    return 0;
}

static int import_directory(const milector_paths *paths, milector_database *db,
                            const char *path, int recursive,
                            milector_import_callback callback, void *user_data,
                            milector_import_stats *stats)
{
    import_dir_ctx ctx;
    ctx.paths = paths;
    ctx.db = db;
    ctx.base = path;
    ctx.recursive = recursive;
    ctx.callback = callback;
    ctx.user_data = user_data;
    ctx.stats = stats;

    return milector_platform_list_dir(path, import_dir_entry, &ctx) ==
           MILECTOR_OK
           ? 1
           : 0;
}

milector_error milector_importer_import_tree(const milector_paths *paths,
        milector_database *db,
        const char *path, int recursive,
        milector_import_callback callback,
        void *user_data,
        milector_import_stats *out_stats)
{
    if (paths == NULL || db == NULL || path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_import_stats stats;
    memset(&stats, 0, sizeof stats);

    if (milector_platform_is_regular_file(path))
    {
        milector_book book;
        milector_error err = milector_importer_import(paths, db, path, &book);
        if (err == MILECTOR_OK)
        {
            stats.imported++;
            if (callback != NULL)
            {
                callback(path, &book, err, user_data);
            }
        }
        else if (err == MILECTOR_ERR_ALREADY_EXISTS)
        {
            stats.duplicates++;
            if (callback != NULL)
            {
                callback(path, &book, err, user_data);
            }
        }
        else
        {
            stats.failed++;
            if (callback != NULL)
            {
                callback(path, NULL, err, user_data);
            }
        }
    }
    else if (milector_platform_is_dir(path))
    {
        if (!import_directory(paths, db, path, recursive, callback, user_data,
                              &stats))
        {
            return MILECTOR_ERR_IO;
        }
    }
    else
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    if (out_stats != NULL)
    {
        *out_stats = stats;
    }
    return MILECTOR_OK;
}
