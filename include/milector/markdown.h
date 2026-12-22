#ifndef MILECTOR_MARKDOWN_H
#define MILECTOR_MARKDOWN_H

#include <stddef.h>

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Convierte Markdown a texto plano apto para la terminal. Reserva un buffer
 * terminado en nulo que el llamador debe liberar con free().
 */
milector_error milector_markdown_render(const char *input, size_t input_len,
                                        char **out_text, size_t *out_len);

/* Carga un archivo Markdown y prepara la fuente del lector. */
milector_error milector_markdown_load(const char *path,
                                      milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_MARKDOWN_H */
