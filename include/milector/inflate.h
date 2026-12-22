#ifndef MILECTOR_INFLATE_H
#define MILECTOR_INFLATE_H

#include <stddef.h>

#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Descomprime un flujo DEFLATE (RFC 1951) desde in hacia out. out_cap es el
 * tamano maximo esperado (normalmente el tamano sin comprimir declarado en el
 * contenedor ZIP). Devuelve MILECTOR_ERR_FORMAT ante datos invalidos.
 */
milector_error milector_inflate(const unsigned char *in, size_t in_size,
                                unsigned char *out, size_t out_cap,
                                size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_INFLATE_H */
