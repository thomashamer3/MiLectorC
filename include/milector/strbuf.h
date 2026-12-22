#ifndef MILECTOR_STRBUF_H
#define MILECTOR_STRBUF_H

#include <stddef.h>

#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Buffer de texto redimensionable terminado en nulo. */
typedef struct milector_strbuf
{
    char *data;
    size_t len;
    size_t cap;
} milector_strbuf;

void milector_strbuf_init(milector_strbuf *buffer);
void milector_strbuf_free(milector_strbuf *buffer);

milector_error milector_strbuf_putc(milector_strbuf *buffer, char c);
milector_error milector_strbuf_put(milector_strbuf *buffer, const char *text,
                                   size_t size);
milector_error milector_strbuf_puts(milector_strbuf *buffer,
                                    const char *text);

/*
 * Devuelve el buffer reservado y reinicia la estructura. El llamador pasa a
 * ser responsable de liberarlo con free().
 */
char *milector_strbuf_detach(milector_strbuf *buffer, size_t *out_size);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_STRBUF_H */
