#ifndef MILECTOR_PATHS_H
#define MILECTOR_PATHS_H

#include <stddef.h>

#include "error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Longitud maxima de una ruta completa, incluido el terminador nulo. */
#define MILECTOR_PATH_MAX 4096

/* Separador de directorios nativo de la plataforma. */
#if defined(_WIN32)
#define MILECTOR_PATH_SEP '\\'
#else
#define MILECTOR_PATH_SEP '/'
#endif

/*
 * Rutas de trabajo resueltas para la sesion actual.
 *
 * En Windows la raiz de datos es %LOCALAPPDATA%\MiLectorC y la de
 * configuracion %APPDATA%\MiLectorC. En Linux se respetan XDG_DATA_HOME
 * y XDG_CONFIG_HOME, con los valores por defecto ~/.local/share/milector
 * y ~/.config/milector.
 */
typedef struct milector_paths
{
    char data_dir[MILECTOR_PATH_MAX];     /* Directorio raiz de datos.        */
    char config_dir[MILECTOR_PATH_MAX];   /* Directorio de configuracion.     */
    char root[MILECTOR_PATH_MAX];         /* Alias de data_dir.               */
    char db_path[MILECTOR_PATH_MAX];      /* library.sqlite3.                 */
    char books_dir[MILECTOR_PATH_MAX];    /* Documentos administrados.        */
    char covers_dir[MILECTOR_PATH_MAX];   /* Portadas generadas.              */
    char cache_dir[MILECTOR_PATH_MAX];    /* Cache de lectura.                */
    char backups_dir[MILECTOR_PATH_MAX];  /* Copias de seguridad.             */
    char logs_dir[MILECTOR_PATH_MAX];     /* Registros locales.               */
    char tmp_dir[MILECTOR_PATH_MAX];      /* Importaciones temporales.        */
} milector_paths;

/* Rellena la estructura con las rutas del usuario actual. */
milector_error milector_paths_resolve(milector_paths *paths);

/*
 * Rellena la estructura tomando root como directorio raiz de datos.
 * Util para pruebas y para abrir bibliotecas en ubicaciones concretas.
 */
milector_error milector_paths_from_root(milector_paths *paths, const char *root);

/* Crea la estructura de directorios si no existe. */
milector_error milector_paths_ensure_dirs(const milector_paths *paths);

/*
 * Devuelve (creandola si hace falta) la carpeta de entrada del usuario:
 * <Documentos>/MiLectorC/Biblioteca. Es el lugar donde el usuario puede
 * colocar sus documentos para importarlos.
 */
milector_error milector_paths_inbox_dir(char *out, size_t size);

/* Une base y nombre con el separador de la plataforma en out. */
milector_error milector_path_join(char *out, size_t size,
                                  const char *base, const char *name);

/*
 * Indica si una ruta relativa es segura: no es absoluta, no contiene
 * unidades de disco ni segmentos "..". Se usa para impedir que un registro
 * de la biblioteca apunte fuera del directorio de datos (seccion 9 del SDD).
 */
int milector_path_is_safe(const char *path);

/*
 * Primitivas de plataforma. Se implementan en
 * src/platform/windows/paths_win.c o src/platform/posix/paths_posix.c.
 */
milector_error milector_platform_data_dir(char *out, size_t size);
milector_error milector_platform_config_dir(char *out, size_t size);
milector_error milector_platform_documents_dir(char *out, size_t size);
int milector_platform_mkdir(const char *path);
int milector_platform_is_dir(const char *path);
int milector_platform_is_regular_file(const char *path);

/*
 * Recorre las entradas directas de una carpeta. name es el nombre de la
 * entrada (sin la ruta). callback devuelve 0 para continuar o distinto de 0
 * para detener el recorrido. Un error del callback se propaga como
 * MILECTOR_ERR_UNKNOWN. Devuelve MILECTOR_ERR_NOT_FOUND si no es una carpeta.
 */
typedef int (*milector_dir_callback)(const char *name, int is_dir,
                                     void *user_data);
milector_error milector_platform_list_dir(const char *path,
        milector_dir_callback callback,
        void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_PATHS_H */
