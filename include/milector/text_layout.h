#ifndef MILECTOR_TEXT_LAYOUT_H
#define MILECTOR_TEXT_LAYOUT_H

#include <stddef.h>

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Decodifica un codepoint UTF-8. Devuelve los bytes consumidos (1..4) o 0
 * si la secuencia es incompleta o invalida. */
size_t milector_utf8_decode(const unsigned char *bytes, size_t size,
                            unsigned int *codepoint);

/* Columnas que ocupa un codepoint en la terminal (0, 1 o 2). */
int milector_utf8_char_width(unsigned int codepoint);

/* Columnas que ocupa una cadena UTF-8 (no cuenta bytes). */
size_t milector_utf8_strwidth(const char *text);

/*
 * Renderiza una pagina de texto adaptada a la terminal.
 *
 * A partir de start_offset, ajusta las lineas al ancho indicado (columns),
 * respetando los limites de palabra cuando es posible, y escribe en buffer
 * tantas filas visuales como indique rows (cada una terminada en '\n'). La
 * paginacion es independiente del formato del documento.
 *
 * out_next_offset recibe el offset de inicio de la pagina siguiente; si
 * coincide con el final del documento, out_eof se activa.
 *
 * El buffer deberia reservar al menos rows * (columns * 4 + 1) + 1 bytes.
 */
milector_error milector_layout_page(milector_text_source *source,
                                    long long start_offset,
                                    int columns, int rows,
                                    char *buffer, size_t buffer_size,
                                    long long *out_next_offset,
                                    int *out_eof);

/*
 * Calcula el offset de inicio de la ultima pagina, recorriendo el documento
 * de principio a fin sin renderizar.
 */
milector_error milector_layout_find_last(milector_text_source *source,
        int columns, int rows,
        long long *out_start);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_TEXT_LAYOUT_H */
