#ifndef MILECTOR_RTF_H
#define MILECTOR_RTF_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un documento RTF y extrae su texto: interpreta los grupos, descarta
 * las tablas de fuentes, colores, estilos e imagenes, y traduce las palabras
 * de control mas comunes (\par, \line, \tab, \uN, \'hh) a texto plano.
 */
milector_error milector_rtf_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_RTF_H */
