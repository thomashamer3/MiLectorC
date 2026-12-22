/*
 * Implementacion Windows del sistema de rutas.
 * Se compila como unidad vacia en plataformas POSIX para que incluir
 * ambos archivos (Windows y POSIX) en un mismo proyecto no genere
 * simbolos duplicados ni errores de compilacion.
 */
#if defined(_WIN32)

#include "milector/paths.h"

#include <direct.h>
#include <stdlib.h>
#include <string.h>
#include <windows.h>

milector_error milector_platform_data_dir(char *out, size_t size)
{
    const char *base = getenv("LOCALAPPDATA");
    if (base == NULL || base[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }
    return milector_path_join(out, size, base, "MiLectorC");
}

milector_error milector_platform_config_dir(char *out, size_t size)
{
    const char *base = getenv("APPDATA");
    if (base == NULL || base[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }
    return milector_path_join(out, size, base, "MiLectorC");
}

milector_error milector_platform_documents_dir(char *out, size_t size)
{
    const char *profile = getenv("USERPROFILE");
    if (profile == NULL || profile[0] == '\0')
    {
        return MILECTOR_ERR_PATH;
    }

    char docs[MILECTOR_PATH_MAX];
    if (milector_path_join(docs, sizeof docs, profile, "Documents") ==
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

    size_t n = strlen(profile);
    if (n + 1 > size)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    memcpy(out, profile, n + 1);
    return MILECTOR_OK;
}

int milector_platform_mkdir(const char *path)
{
    return _mkdir(path);
}

int milector_platform_is_dir(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
}

int milector_platform_is_regular_file(const char *path)
{
    DWORD attributes = GetFileAttributesA(path);
    return attributes != INVALID_FILE_ATTRIBUTES &&
           (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
}

milector_error milector_platform_list_dir(const char *path,
        milector_dir_callback callback,
        void *user_data)
{
    if (path == NULL || callback == NULL || !milector_platform_is_dir(path))
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    char pattern[MILECTOR_PATH_MAX];
    if (milector_path_join(pattern, sizeof pattern, path, "*") != MILECTOR_OK)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }

    WIN32_FIND_DATAA entry;
    HANDLE handle = FindFirstFileA(pattern, &entry);
    if (handle == INVALID_HANDLE_VALUE)
    {
        return MILECTOR_ERR_IO;
    }

    milector_error err = MILECTOR_OK;
    do
    {
        if (strcmp(entry.cFileName, ".") == 0 ||
                strcmp(entry.cFileName, "..") == 0)
        {
            continue;
        }
        int is_dir = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (callback(entry.cFileName, is_dir, user_data) != 0)
        {
            err = MILECTOR_ERR_UNKNOWN;
            break;
        }
    }
    while (FindNextFileA(handle, &entry));

    FindClose(handle);
    return err;
}

#endif /* _WIN32 */
