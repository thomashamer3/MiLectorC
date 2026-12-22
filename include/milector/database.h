#ifndef MILECTOR_DATABASE_H
#define MILECTOR_DATABASE_H

#include "sqlite3.h"

#include "book.h"
#include "collection.h"
#include "error.h"
#include "paths.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Version de esquema actual, almacenada en PRAGMA user_version. */
#define MILECTOR_SCHEMA_VERSION 3

/* Conexion abierta a library.sqlite3. */
typedef struct milector_database
{
    sqlite3 *handle;
    char path[MILECTOR_PATH_MAX];
} milector_database;

/* Abre (y crea si es necesario) la base de datos en path. */
milector_error milector_db_open(milector_database *db, const char *path);

/* Cierra la conexion y libera los recursos asociados. */
void milector_db_close(milector_database *db);

/* Aplica las migraciones pendientes hasta MILECTOR_SCHEMA_VERSION. */
milector_error milector_db_migrate(milector_database *db);

/* Devuelve la version de esquema registrada en la base de datos. */
int milector_db_schema_version(milector_database *db);

/*
 * Crea una copia de seguridad consistente de la base de datos en dest_path
 * mediante la API de backup de SQLite. Si dest_path ya existe, se sobreescribe.
 */
milector_error milector_db_backup(milector_database *db, const char *dest_path);

/*
 * Restaura el contenido de la base de datos desde una copia de seguridad,
 * reemplazando su contenido. Devuelve MILECTOR_ERR_NOT_FOUND si src_path no
 * existe o no es una base de datos valida.
 */
milector_error milector_db_restore(milector_database *db, const char *src_path);

/* Cuenta los documentos registrados en la biblioteca. */
milector_error milector_db_count_books(milector_database *db,
                                       long long *out_count);

/* Callback invocado por cada documento durante el listado. */
typedef void (*milector_book_callback)(const milector_book *book,
                                       void *user_data);

/* Recorre los documentos ordenados por titulo (sin distinguir mayusculas). */
milector_error milector_db_list_books(milector_database *db,
                                      milector_book_callback callback,
                                      void *user_data);

/* Busca por titulo, autor o nombre de archivo (coincidencia parcial). */
milector_error milector_db_search_books(milector_database *db,
                                        const char *query,
                                        milector_book_callback callback,
                                        void *user_data);

/* Recupera un documento por su identificador. */
milector_error milector_db_get_book(milector_database *db, const char *id,
                                    milector_book *out_book);

/*
 * Devuelve el menor identificador visible (code) positivo libre. Es un entero
 * autoincremental que se reutiliza cuando se elimina un documento.
 */
milector_error milector_db_next_book_code(milector_database *db,
        long long *out_code);

/* Recupera un documento por su identificador visible (code). */
milector_error milector_db_get_book_by_code(milector_database *db,
        long long code,
        milector_book *out_book);

/*
 * Busca un documento con el mismo hash y tamano. Devuelve MILECTOR_OK si
 * encuentra un duplicado (copiando sus datos en out_book) o
 * MILECTOR_ERR_NOT_FOUND si no existe.
 */
milector_error milector_db_find_duplicate(milector_database *db,
        const char *file_hash,
        long long file_size,
        milector_book *out_book);

/* Inserta un documento nuevo mediante una transaccion. */
milector_error milector_db_insert_book(milector_database *db,
                                       const milector_book *book);

/* Elimina un documento por su identificador. */
milector_error milector_db_delete_book(milector_database *db,
                                       const char *id);

/*
 * Recupera el progreso de lectura de un libro. Devuelve
 * MILECTOR_ERR_NOT_FOUND si el libro no tiene progreso registrado.
 */
milector_error milector_db_get_progress(milector_database *db,
                                        const char *book_id,
                                        char *location, size_t location_size,
                                        double *ratio, char *reading_mode,
                                        size_t mode_size);

/* Inserta o actualiza el progreso de lectura de un libro (upsert). */
milector_error milector_db_set_progress(milector_database *db,
                                        const char *book_id,
                                        const char *location, double ratio,
                                        const char *reading_mode);

/* Actualiza el estado de lectura y la fecha de ultima apertura. */
milector_error milector_db_set_status(milector_database *db, const char *id,
                                      const char *status);

/* ---------------------------- Consultas ---------------------------- */

typedef enum milector_sort_field
{
    MILECTOR_SORT_TITLE = 0,
    MILECTOR_SORT_AUTHOR,
    MILECTOR_SORT_IMPORTED,
    MILECTOR_SORT_LAST_OPENED,
    MILECTOR_SORT_STATUS,
    /* Orden por defecto: agrupa por estado (leyendo, terminado, sin leer) y,
     * dentro de cada grupo, por identificador visible ascendente. */
    MILECTOR_SORT_STATUS_GROUP
} milector_sort_field;

/* Criterios de busqueda, filtrado y ordenacion de la biblioteca. */
typedef struct milector_book_query
{
    const char *text;        /* Busqueda parcial o NULL.                  */
    const char *format;      /* Formato exacto o NULL.                    */
    const char *status;      /* Estado exacto o NULL.                     */
    int favorite_only;       /* 1 para listar solo favoritos.             */
    long long collection_id; /* >0 para filtrar por coleccion.            */
    milector_sort_field sort;
    int descending;          /* 1 para orden descendente.                 */
} milector_book_query;

/* Recorre los documentos que cumplen los criterios de la consulta. */
milector_error milector_db_query_books(milector_database *db,
                                       const milector_book_query *query,
                                       milector_book_callback callback,
                                       void *user_data);

/* Marca o desmarca un documento como favorito. */
milector_error milector_db_set_favorite(milector_database *db,
                                        const char *id, int favorite);

/* --------------------------- Colecciones --------------------------- */

/* Crea una coleccion. Devuelve MILECTOR_ERR_ALREADY_EXISTS si el nombre
 * ya existe. */
milector_error milector_db_create_collection(milector_database *db,
        const char *name,
        const char *description,
        long long *out_id);

/* Recorre todas las colecciones ordenadas por nombre. */
milector_error milector_db_list_collections(milector_database *db,
        milector_collection_callback cb,
        void *user_data);

/* Elimina una coleccion y sus relaciones. */
milector_error milector_db_delete_collection(milector_database *db,
        long long collection_id);

/* Anade un documento a una coleccion (idempotente). */
milector_error milector_db_add_book_to_collection(milector_database *db,
        long long collection_id,
        const char *book_id);

/* Quita un documento de una coleccion. */
milector_error milector_db_remove_book_from_collection(
    milector_database *db, long long collection_id, const char *book_id);

/* Cuenta los documentos de una coleccion. */
milector_error milector_db_count_collection_books(milector_database *db,
        long long collection_id,
        long long *out_count);

/* --------------------------- Marcadores --------------------------- */

#define MILECTOR_BOOKMARK_LOCATION_MAX 256
#define MILECTOR_BOOKMARK_LABEL_MAX 128

typedef struct milector_bookmark
{
    long long id;
    char book_id[MILECTOR_BOOK_ID_MAX];
    char location[MILECTOR_BOOKMARK_LOCATION_MAX];
    char label[MILECTOR_BOOKMARK_LABEL_MAX];
    char created_at[32];
} milector_bookmark;

typedef void (*milector_bookmark_callback)(const milector_bookmark *bookmark,
        void *user_data);

/* Anade un marcador; devuelve su identificador en out_id (puede ser NULL). */
milector_error milector_db_add_bookmark(milector_database *db,
                                        const char *book_id,
                                        const char *location,
                                        const char *label,
                                        long long *out_id);

/* Recorre los marcadores de un libro ordenados por identificador. */
milector_error milector_db_list_bookmarks(milector_database *db,
        const char *book_id,
        milector_bookmark_callback callback,
        void *user_data);

/* Elimina un marcador por su identificador. */
milector_error milector_db_delete_bookmark(milector_database *db,
        long long bookmark_id);

/* ---------------------------- Notas ------------------------------- */

#define MILECTOR_ANNOTATION_NOTE_MAX 1024

typedef struct milector_annotation
{
    long long id;
    char book_id[MILECTOR_BOOK_ID_MAX];
    char location[MILECTOR_BOOKMARK_LOCATION_MAX];
    char note[MILECTOR_ANNOTATION_NOTE_MAX];
    char created_at[32];
} milector_annotation;

typedef void (*milector_annotation_callback)(
    const milector_annotation *annotation, void *user_data);

/* Anade una nota en una ubicacion; devuelve su id en out_id (puede ser NULL). */
milector_error milector_db_add_annotation(milector_database *db,
        const char *book_id,
        const char *location,
        const char *note,
        long long *out_id);

/* Recorre las notas de un libro ordenadas por identificador. */
milector_error milector_db_list_annotations(
    milector_database *db, const char *book_id,
    milector_annotation_callback callback, void *user_data);

/* Elimina una nota por su identificador. */
milector_error milector_db_delete_annotation(milector_database *db,
        long long annotation_id);

/* -------------------------- Estadisticas -------------------------- */

typedef struct milector_reading_session
{
    long long id;
    char book_id[MILECTOR_BOOK_ID_MAX];
    char started_at[32];
    long long duration_seconds;
} milector_reading_session;

typedef void (*milector_session_callback)(
    const milector_reading_session *session, void *user_data);

/* Registra una sesion de lectura (RF-04). */
milector_error milector_db_add_session(milector_database *db,
                                       const char *book_id,
                                       const char *started_at,
                                       long long duration_seconds,
                                       long long *out_id);

/* Recorre las sesiones de un libro ordenadas por identificador. */
milector_error milector_db_list_sessions(milector_database *db,
        const char *book_id,
        milector_session_callback callback,
        void *user_data);

/* Suma el tiempo de lectura acumulado de un libro. */
milector_error milector_db_total_reading_seconds(milector_database *db,
        const char *book_id,
        long long *out_seconds);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_DATABASE_H */
