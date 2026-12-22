#ifndef MILECTOR_UNZIP_H
#define MILECTOR_UNZIP_H

#include <stddef.h>

#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Archivo ZIP abierto en memoria. */
typedef struct milector_zip milector_zip;

milector_error milector_zip_open(const char *path, milector_zip **out_zip);
void milector_zip_close(milector_zip *zip);

size_t milector_zip_count(const milector_zip *zip);
const char *milector_zip_name(const milector_zip *zip, size_t index);

/* Lee una entrada (por indice o por nombre) y devuelve un buffer malloc. */
milector_error milector_zip_read_index(const milector_zip *zip, size_t index,
                                       unsigned char **out_data,
                                       size_t *out_size);
milector_error milector_zip_read(const milector_zip *zip, const char *name,
                                 unsigned char **out_data, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_UNZIP_H */
