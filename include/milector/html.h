#ifndef MILECTOR_HTML_H
#define MILECTOR_HTML_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un documento HTML o XHTML y extrae su contenido legible: descarta
 * etiquetas, guiones de script y style, decodifica entidades y conserva la
 * estructura de bloques. El titulo se toma del elemento <title>.
 */
milector_error milector_html_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_HTML_H */
