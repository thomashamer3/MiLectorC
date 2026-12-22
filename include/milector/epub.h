#ifndef MILECTOR_EPUB_H
#define MILECTOR_EPUB_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un EPUB: analiza el contenedor ZIP, extrae metadatos y el orden de
 * lectura (OPF/spine), convierte cada capitulo XHTML a texto y prepara la
 * fuente del lector con navegacion por capitulos.
 */
milector_error milector_epub_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_EPUB_H */
