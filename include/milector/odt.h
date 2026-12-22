#ifndef MILECTOR_ODT_H
#define MILECTOR_ODT_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un documento ODT (OpenDocument Text dentro de un contenedor ZIP) y
 * extrae el texto de content.xml. Los parrafos text:p y los titulos text:h se
 * separan con saltos de linea; los metadatos opcionales se toman de meta.xml.
 */
milector_error milector_odt_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_ODT_H */
