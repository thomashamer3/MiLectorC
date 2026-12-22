#ifndef MILECTOR_PROGRESS_H
#define MILECTOR_PROGRESS_H

#include <stddef.h>

#include "milector/database.h"
#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

#define MILECTOR_PROGRESS_LOCATION_MAX 256
#define MILECTOR_PROGRESS_MODE_MAX 16

/* Modos de lectura admitidos por la columna reading_mode. */
#define MILECTOR_READING_MODE_SCROLL "scroll"
#define MILECTOR_READING_MODE_PAGED "paged"

/*
 * Progreso de lectura de un documento. La ubicacion se guarda como cadena
 * independiente de la interfaz; para TXT representa un desplazamiento.
 */
typedef struct milector_reading_progress
{
    char location[MILECTOR_PROGRESS_LOCATION_MAX];
    double ratio;
    char reading_mode[MILECTOR_PROGRESS_MODE_MAX];
    int found;
} milector_reading_progress;

/* Carga el progreso de un libro. out->found indica si existia. */
milector_error milector_progress_load(milector_database *db,
                                      const char *book_id,
                                      milector_reading_progress *out);

/* Guarda o actualiza el progreso de un libro (upsert). */
milector_error milector_progress_save(milector_database *db,
                                      const char *book_id,
                                      const char *location, double ratio,
                                      const char *reading_mode);

/* Serializa y parsea ubicaciones TXT basadas en desplazamiento. */
void milector_progress_format_offset(long long offset, char *out, size_t size);
milector_error milector_progress_parse_offset(const char *location,
        long long *out_offset);

/*
 * Serializa y parsea ubicaciones de paginas fijas (PDF). El formato es
 * "p:<pagina>", con la pagina contada desde 1.
 */
void milector_progress_format_page(long long page, char *out, size_t size);
milector_error milector_progress_parse_page(const char *location,
        long long *out_page);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_PROGRESS_H */
