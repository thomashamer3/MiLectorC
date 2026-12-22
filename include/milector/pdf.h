#ifndef MILECTOR_PDF_H
#define MILECTOR_PDF_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un PDF y prepara la fuente del lector con el texto extraido.
 *
 * Implementa un lector autonomo, sin dependencias externas: analiza los
 * objetos indirectos, recorre el arbol de paginas, decodifica los flujos de
 * contenido (FlateDecode sin predicadores) y extrae el texto de los
 * operadores de texto (Tj, TJ, ', "). Cada pagina se registra como un
 * capitulo para permitir la navegacion pagina a pagina y marca el lector
 * como de paginas fijas.
 *
 * Limitaciones: no interpreta cifrado, LZW/JPX, tipografias con mapas ToUnicode
 * complejos ni OCR sobre paginas escaneadas; en esos casos el texto puede ser
 * parcial o vacio. Ver docs/formats.md.
 */
milector_error milector_pdf_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_PDF_H */
