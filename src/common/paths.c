#include "milector/paths.h"

#include <string.h>

milector_error milector_path_join(char *out, size_t size,
                                  const char *base, const char *name)
{
    if (out == NULL || base == NULL || name == NULL || size == 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    size_t base_len = strlen(base);
    size_t name_len = strlen(name);
    int needs_sep = (base_len > 0 && base[base_len - 1] != '/' &&
                     base[base_len - 1] != '\\');
    size_t total = base_len + (needs_sep ? 1u : 0u) + name_len;

    if (total + 1u > size)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    memcpy(out, base, base_len);
    size_t pos = base_len;
    if (needs_sep)
    {
        out[pos++] = MILECTOR_PATH_SEP;
    }
    memcpy(out + pos, name, name_len);
    out[pos + name_len] = '\0';
    return MILECTOR_OK;
}

int milector_path_is_safe(const char *path)
{
    if (path == NULL || path[0] == '\0')
    {
        return 0;
    }
    if (path[0] == '/' || path[0] == '\\' || strchr(path, ':') != NULL)
    {
        return 0;
    }
    const char *p = path;
    while (*p != '\0')
    {
        while (*p == '/' || *p == '\\')
        {
            p++;
        }
        const char *segment = p;
        while (*p != '\0' && *p != '/' && *p != '\\')
        {
            p++;
        }
        size_t len = (size_t)(p - segment);
        if (len == 2 && segment[0] == '.' && segment[1] == '.')
        {
            return 0;
        }
    }
    return 1;
}

static milector_error fill_children(milector_paths *paths)
{
    const struct
    {
        char *out;
        size_t size;
        const char *name;
    } children[] =
    {
        { paths->db_path, sizeof paths->db_path, "library.sqlite3" },
        { paths->books_dir, sizeof paths->books_dir, "books" },
        { paths->covers_dir, sizeof paths->covers_dir, "covers" },
        { paths->cache_dir, sizeof paths->cache_dir, "cache" },
        { paths->backups_dir, sizeof paths->backups_dir, "backups" },
        { paths->logs_dir, sizeof paths->logs_dir, "logs" },
        { paths->tmp_dir, sizeof paths->tmp_dir, "tmp" },
    };

    for (size_t i = 0; i < sizeof children / sizeof children[0]; ++i)
    {
        milector_error err = milector_path_join(children[i].out,
                                                children[i].size,
                                                paths->root,
                                                children[i].name);
        if (err != MILECTOR_OK)
        {
            return err;
        }
    }
    return MILECTOR_OK;
}

milector_error milector_paths_from_root(milector_paths *paths, const char *root)
{
    if (paths == NULL || root == NULL || root[0] == '\0')
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    if (strlen(root) >= MILECTOR_PATH_MAX)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    memset(paths, 0, sizeof *paths);
    memcpy(paths->data_dir, root, strlen(root) + 1);
    memcpy(paths->config_dir, root, strlen(root) + 1);
    memcpy(paths->root, root, strlen(root) + 1);

    return fill_children(paths);
}

milector_error milector_paths_resolve(milector_paths *paths)
{
    if (paths == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    char data_dir[MILECTOR_PATH_MAX];
    milector_error err = milector_platform_data_dir(data_dir,
                         sizeof data_dir);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    char config_dir[MILECTOR_PATH_MAX];
    err = milector_platform_config_dir(config_dir, sizeof config_dir);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    err = milector_paths_from_root(paths, data_dir);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    memcpy(paths->config_dir, config_dir, strlen(config_dir) + 1);
    return MILECTOR_OK;
}

static milector_error ensure_dir(const char *dir)
{
    if (milector_platform_is_dir(dir))
    {
        return MILECTOR_OK;
    }
    if (milector_platform_mkdir(dir) == 0)
    {
        return MILECTOR_OK;
    }
    return milector_platform_is_dir(dir) ? MILECTOR_OK : MILECTOR_ERR_IO;
}

milector_error milector_paths_inbox_dir(char *out, size_t size)
{
    if (out == NULL || size == 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    char documents[MILECTOR_PATH_MAX];
    milector_error err = milector_platform_documents_dir(documents,
                         sizeof documents);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    char base[MILECTOR_PATH_MAX];
    if (milector_path_join(base, sizeof base, documents, "MiLectorC") !=
            MILECTOR_OK)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    if (ensure_dir(base) != MILECTOR_OK)
    {
        return MILECTOR_ERR_IO;
    }

    char biblioteca[MILECTOR_PATH_MAX];
    if (milector_path_join(biblioteca, sizeof biblioteca, base, "Biblioteca") !=
            MILECTOR_OK)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    if (ensure_dir(biblioteca) != MILECTOR_OK)
    {
        return MILECTOR_ERR_IO;
    }

    size_t n = strlen(biblioteca);
    if (n + 1 > size)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(out, biblioteca, n + 1);
    return MILECTOR_OK;
}

milector_error milector_paths_ensure_dirs(const milector_paths *paths)
{
    if (paths == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    /* El directorio raiz debe existir antes que sus subdirectorios. */
    const char *dirs[] =
    {
        paths->root,
        paths->config_dir,
        paths->books_dir,
        paths->covers_dir,
        paths->cache_dir,
        paths->backups_dir,
        paths->logs_dir,
        paths->tmp_dir,
    };

    for (size_t i = 0; i < sizeof dirs / sizeof dirs[0]; ++i)
    {
        milector_error err = ensure_dir(dirs[i]);
        if (err != MILECTOR_OK)
        {
            return err;
        }
    }

    return MILECTOR_OK;
}
