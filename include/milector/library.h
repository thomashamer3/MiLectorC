#ifndef MILECTOR_LIBRARY_H
#define MILECTOR_LIBRARY_H

#include "milector/book.h"
#include "milector/database.h"
#include "milector/error.h"
#include "milector/importer.h"
#include "milector/paths.h"
#include "milector/progress.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Servicio de biblioteca. Compone el sistema de rutas, la persistencia
 * SQLite y el importador. Las interfaces (CLI/TUI) deben usar este servicio
 * en lugar de acceder directamente a las tablas.
 */
typedef struct milector_library
{
    milector_paths paths;
    milector_database db;
    int opened;
} milector_library;

/*
 * Abre la biblioteca del usuario actual: resuelve las rutas, crea los
 * directorios, abre la base de datos y aplica las migraciones.
 */
milector_error milector_library_open(milector_library *library);

/*
 * Igual que milector_library_open pero usando root como directorio de datos.
 * Pensado para pruebas y para bibliotecas en ubicaciones concretas.
 */
milector_error milector_library_open_root(milector_library *library,
        const char *root);

/* Cierra la conexion con la base de datos. */
void milector_library_close(milector_library *library);

/* Importa un documento a la biblioteca (ver milector_importer_import). */
milector_error milector_library_import(milector_library *library,
                                       const char *source_path,
                                       milector_book *out_book);

/*
 * Igual que milector_library_import pero, con force != 0, importa una copia
 * nueva aunque ya exista un duplicado.
 */
milector_error milector_library_import_ex(milector_library *library,
        const char *source_path, int force,
        milector_book *out_book);

/*
 * Importa un archivo o una carpeta completa. Si path es una carpeta se
 * recorren sus documentos y, con recursive != 0, tambien las subcarpetas
 * (ver milector_importer_import_tree).
 */
milector_error milector_library_import_tree(milector_library *library,
        const char *path, int recursive,
        milector_import_callback callback,
        void *user_data,
        milector_import_stats *out_stats);

/* Lista los documentos ordenados por titulo. */
milector_error milector_library_list(milector_library *library,
                                     milector_book_callback callback,
                                     void *user_data);

/* Busca documentos por titulo, autor o nombre de archivo. */
milector_error milector_library_search(milector_library *library,
                                       const char *query,
                                       milector_book_callback callback,
                                       void *user_data);

/* Cuenta los documentos registrados. */
milector_error milector_library_count(milector_library *library,
                                      long long *out_count);

/* Recupera un documento por su identificador. */
milector_error milector_library_get(milector_library *library, const char *id,
                                    milector_book *out_book);

/* Recupera un documento por su identificador visible (code) entero. */
milector_error milector_library_get_by_code(milector_library *library,
        long long code,
        milector_book *out_book);

/* Carga el progreso de lectura de un documento. */
milector_error milector_library_progress_load(
    milector_library *library, const char *id,
    milector_reading_progress *out_progress);

/* Guarda el progreso de lectura de un documento. */
milector_error milector_library_progress_save(milector_library *library,
        const char *id,
        const char *location,
        double ratio,
        const char *reading_mode);

/* Actualiza el estado de lectura y la fecha de ultima apertura. */
milector_error milector_library_set_status(milector_library *library,
        const char *id,
        const char *status);

/* Recorre los documentos que cumplen los criterios de la consulta. */
milector_error milector_library_query(milector_library *library,
                                      const milector_book_query *query,
                                      milector_book_callback callback,
                                      void *user_data);

/* Marca o desmarca un documento como favorito. */
milector_error milector_library_set_favorite(milector_library *library,
        const char *id, int favorite);

/* Crea una coleccion. */
milector_error milector_library_collection_create(
    milector_library *library, const char *name, const char *description,
    long long *out_id);

/* Recorre las colecciones existentes. */
milector_error milector_library_collection_list(
    milector_library *library, milector_collection_callback callback,
    void *user_data);

/* Elimina una coleccion. */
milector_error milector_library_collection_delete(milector_library *library,
        long long collection_id);

/* Anade un documento a una coleccion. */
milector_error milector_library_collection_add(
    milector_library *library, long long collection_id, const char *book_id);

/* Quita un documento de una coleccion. */
milector_error milector_library_collection_remove(
    milector_library *library, long long collection_id, const char *book_id);

/*
 * Elimina un documento de la biblioteca: borra su registro y el archivo
 * administrado. Nunca toca el archivo original desde el que se importo.
 */
milector_error milector_library_remove(milector_library *library,
                                       const char *id);

/*
 * Crea una copia de seguridad consistente de la base de datos. Si dest_path
 * es NULL se genera un nombre con marca de tiempo dentro del directorio de
 * copias de la biblioteca. Si out_path no es NULL recibe la ruta usada.
 */
milector_error milector_library_backup(milector_library *library,
                                       const char *dest_path, char *out_path,
                                       size_t out_size);

/*
 * Restaura la base de datos a partir de una copia de seguridad existente,
 * reemplazando su contenido. El archivo de copia no se modifica.
 */
milector_error milector_library_restore(milector_library *library,
                                        const char *src_path);

/* Anade un marcador a un libro en una ubicacion concreta. */
milector_error milector_library_add_bookmark(milector_library *library,
        const char *book_id,
        const char *location,
        const char *label,
        long long *out_id);

/* Recorre los marcadores de un libro. */
milector_error milector_library_list_bookmarks(
    milector_library *library, const char *book_id,
    milector_bookmark_callback callback, void *user_data);

/* Elimina un marcador por su identificador. */
milector_error milector_library_delete_bookmark(milector_library *library,
        long long bookmark_id);

/* Anade una nota a un libro en una ubicacion concreta. */
milector_error milector_library_add_annotation(milector_library *library,
        const char *book_id,
        const char *location,
        const char *note,
        long long *out_id);

/* Recorre las notas de un libro. */
milector_error milector_library_list_annotations(
    milector_library *library, const char *book_id,
    milector_annotation_callback callback, void *user_data);

/* Elimina una nota por su identificador. */
milector_error milector_library_delete_annotation(milector_library *library,
        long long annotation_id);

/* Registra una sesion de lectura de la duracion indicada (en segundos). */
milector_error milector_library_add_session(milector_library *library,
        const char *book_id,
        long long duration_seconds);

/* Recorre las sesiones de lectura de un libro. */
milector_error milector_library_list_sessions(
    milector_library *library, const char *book_id,
    milector_session_callback callback, void *user_data);

/* Tiempo de lectura acumulado de un libro, en segundos. */
milector_error milector_library_total_reading_seconds(
    milector_library *library, const char *book_id, long long *out_seconds);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_LIBRARY_H */
