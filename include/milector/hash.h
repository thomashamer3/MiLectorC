#ifndef MILECTOR_HASH_H
#define MILECTOR_HASH_H

#include <stddef.h>

#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Longitud del hash en hexadecimal (FNV-1a de 64 bits) mas terminador. */
#define MILECTOR_HASH_HEX_MAX 17

/*
 * Hash FNV-1a de 64 bits. Es rapido, determinista y no requiere
 * dependencias externas; suficiente para detectar duplicados en la
 * biblioteca local.
 */
typedef struct milector_hash
{
    unsigned long long value;
} milector_hash;

void milector_hash_init(milector_hash *hash);
void milector_hash_update(milector_hash *hash, const void *data, size_t size);
unsigned long long milector_hash_value(const milector_hash *hash);
void milector_hash_hex(const milector_hash *hash, char *out, size_t size);

/*
 * Calcula el hash y el tamano de un archivo leyendolo por bloques.
 * Devuelve MILECTOR_ERR_IO si no se puede leer.
 */
milector_error milector_hash_file(const char *path, milector_hash *out_hash,
                                  long long *out_size);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_HASH_H */
