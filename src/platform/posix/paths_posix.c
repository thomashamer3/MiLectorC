/*
 * Implementacion POSIX del sistema de rutas.
 * Se compila como unidad vacia en plataformas Windows para que incluir
 * ambos archivos (Windows y POSIX) en un mismo proyecto no genere
 * simbolos duplicados ni errores de compilacion.
 */
#if !defined(_WIN32)

#include "milector/paths.h"

#include <dirent.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>

milector_error milector_platform_data_dir(char *out, size_t size)
{
    const char *xdg = getenv("XDG_DATA_HOME");
    if (xdg != NULL && xdg[0] != '\0')
    {
        return milector_path_join(out, size, xdg, "milector");
    }

    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }

    char base[MILECTOR_PATH_MAX];
    milector_error err = milector_path_join(base, sizeof base, home,
                                            ".local/share");
    if (err != MILECTOR_OK)
    {
        return err;
    }
    return milector_path_join(out, size, base, "milector");
}

milector_error milector_platform_config_dir(char *out, size_t size)
{
    const char *xdg = getenv("XDG_CONFIG_HOME");
    if (xdg != NULL && xdg[0] != '\0')
    {
        return milector_path_join(out, size, xdg, "milector");
    }

    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }

    char base[MILECTOR_PATH_MAX];
    milector_error err = milector_path_join(base, sizeof base, home, ".config");
    if (err != MILECTOR_OK)
    {
        return err;
    }
    return milector_path_join(out, size, base, "milector");
}

milector_error milector_platform_documents_dir(char *out, size_t size)
{
    const char *home = getenv("HOME");
    if (home == NULL || home[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }

    char docs[MILECTOR_PATH_MAX];
    if (milector_path_join(docs, sizeof docs, home, "Documents") ==
            MILECTOR_OK && milector_platform_is_dir(docs))
    {
        size_t n = strlen(docs);
        if (n + 1 > size)
        {
            return MILECTOR_ERR_BUFFER_TOO_SMALL;
        }
        memcpy(out, docs, n + 1);
        return MILECTOR_OK;
    }

    size_t n = strlen(home);
    if (n + 1 > size)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(out, home, n + 1);
    return MILECTOR_OK;
}

int milector_platform_mkdir(const char *path)
{
    return mkdir(path, 0755) == 0 ? 0 : -1;
}

int milector_platform_is_dir(const char *path)
{
    struct stat info;
    if (stat(path, &info) != 0)
    {
        return 0;
    }
    return S_ISDIR(info.st_mode) ? 1 : 0;
}

int milector_platform_is_regular_file(const char *path)
{
    struct stat info;
    if (stat(path, &info) != 0)
    {
        return 0;
    }
    return S_ISREG(info.st_mode) ? 1 : 0;
}

milector_error milector_platform_list_dir(const char *path,
        milector_dir_callback callback,
        void *user_data)
{
    if (path == NULL || callback == NULL || !milector_platform_is_dir(path))
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    DIR *dir = opendir(path);
    if (dir == NULL)
    {
        return MILECTOR_ERR_IO;
    }

    milector_error err = MILECTOR_OK;
    struct dirent *entry;
    while ((entry = readdir(dir)) != NULL)
    {
        if (strcmp(entry->d_name, ".") == 0 ||
                strcmp(entry->d_name, "..") == 0)
        {
            continue;
        }

        char full[MILECTOR_PATH_MAX];
        int is_dir = 0;
        if (milector_path_join(full, sizeof full, path, entry->d_name) ==
                MILECTOR_OK)
        {
            is_dir = milector_platform_is_dir(full);
        }
        if (callback(entry->d_name, is_dir, user_data) != 0)
        {
            err = MILECTOR_ERR_UNKNOWN;
            break;
        }
    }

    closedir(dir);
    return err;
}

#endif /* !_WIN32 */
