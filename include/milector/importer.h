#ifndef MILECTOR_IMPORTER_H
#define MILECTOR_IMPORTER_H

#include "milector/book.h"
#include "milector/database.h"
#include "milector/error.h"
#include "milector/paths.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Importa source_path a la biblioteca administrada.
 *
 * El proceso reproduce los pasos de RF-02 del SDD: validar el archivo,
 * detectar el formato por contenido, calcular hash y tamano, comprobar
 * duplicados, copiar a un archivo temporal dentro de la biblioteca, mover
 * el archivo a su ubicacion definitiva y registrar los metadatos en SQLite
 * mediante una transaccion. Ante cualquier error se eliminan los archivos
 * temporales y no queda ningun documento incompleto visible.
 *
 * Codigos de retorno relevantes:
 *   MILECTOR_OK                  importacion correcta (out_book relleno).
 *   MILECTOR_ERR_ALREADY_EXISTS  duplicado; out_book recibe el existente.
 *   MILECTOR_ERR_NOT_FOUND       la ruta de origen no existe o no es un archivo.
 *   MILECTOR_ERR_IO              fallo de lectura/escritura.
 *   MILECTOR_ERR_DB_QUERY        fallo al registrar en la base de datos.
 */
milector_error milector_importer_import(const milector_paths *paths,
                                        milector_database *db,
                                        const char *source_path,
                                        milector_book *out_book);

/*
 * Igual que milector_importer_import pero, si force es distinto de cero,
 * omite la deteccion de duplicados y registra una copia nueva del documento.
 */
milector_error milector_importer_import_ex(const milector_paths *paths,
        milector_database *db,
        const char *source_path, int force,
        milector_book *out_book);

/* Resumen del resultado de importar un archivo o una carpeta completa. */
typedef struct milector_import_stats
{
    long long imported;   /* Documentos nuevos.                           */
    long long duplicates; /* Archivos ya presentes en la biblioteca.      */
    long long skipped;    /* Entradas ignoradas (ocultas, sin extension). */
    long long failed;     /* Importaciones con error.                     */
} milector_import_stats;

/*
 * Callback invocado por cada archivo procesado. book apunta al documento
 * importado (o al existente si result es MILECTOR_ERR_ALREADY_EXISTS) y
 * puede ser NULL en otros errores.
 */
typedef void (*milector_import_callback)(const char *source_path,
        const milector_book *book,
        milector_error result,
        void *user_data);

/*
 * Importa un archivo o todos los documentos de una carpeta.
 *
 * Si path es un archivo se comporta como milector_importer_import. Si es una
 * carpeta recorre sus entradas y, cuando recursive es distinto de cero,
 * tambien las subcarpetas. Se ignoran las entradas ocultas (que empiezan por
 * punto). El callback, si no es NULL, recibe el resultado de cada archivo.
 * Las estadisticas se acumulan en out_stats (puede ser NULL).
 */
milector_error milector_importer_import_tree(const milector_paths *paths,
        milector_database *db,
        const char *path, int recursive,
        milector_import_callback callback,
        void *user_data,
        milector_import_stats *out_stats);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_IMPORTER_H */
