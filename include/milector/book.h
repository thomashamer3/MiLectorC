#ifndef MILECTOR_BOOK_H
#define MILECTOR_BOOK_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MILECTOR_BOOK_ID_MAX 64
#define MILECTOR_BOOK_TITLE_MAX 512
#define MILECTOR_BOOK_AUTHOR_MAX 256
#define MILECTOR_BOOK_FORMAT_MAX 32
#define MILECTOR_BOOK_HASH_MAX 64
#define MILECTOR_BOOK_PATH_MAX 4096

/* Estado de lectura de un documento. Coincide con la columna status. */
typedef enum milector_reading_status
{
    MILECTOR_STATUS_UNREAD = 0,
    MILECTOR_STATUS_READING = 1,
    MILECTOR_STATUS_FINISHED = 2
} milector_reading_status;

/*
 * Representacion en memoria de una fila de la tabla books.
 * Todos los campos de texto estan terminados en nulo.
 */
typedef struct milector_book
{
    char id[MILECTOR_BOOK_ID_MAX];
    long long code; /* Identificador visible, entero y reutilizable. */
    char title[MILECTOR_BOOK_TITLE_MAX];
    char author[MILECTOR_BOOK_AUTHOR_MAX];
    char format[MILECTOR_BOOK_FORMAT_MAX];
    char relative_path[MILECTOR_BOOK_PATH_MAX];
    char original_name[MILECTOR_BOOK_PATH_MAX];
    long long file_size;
    char file_hash[MILECTOR_BOOK_HASH_MAX];
    milector_reading_status status;
    int is_favorite;
} milector_book;

/* Conversion entre el enum y su representacion textual (columna status). */
const char *milector_book_status_to_string(milector_reading_status status);
milector_reading_status milector_book_status_from_string(const char *value);

/*
 * Genera un identificador interno unico (32 caracteres hexadecimales).
 * Combina seed (si no es NULL), el reloj, un contador y entropia de
 * direccion; out debe tener capacidad suficiente (>= 33 bytes).
 */
void milector_book_generate_id(char *out, size_t size, const char *seed);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_BOOK_H */
