#ifndef MILECTOR_DOCX_H
#define MILECTOR_DOCX_H

#include "milector/error.h"
#include "milector/reader.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Carga un documento DOCX (WordprocessingML dentro de un contenedor ZIP) y
 * extrae el texto de word/document.xml. Los parrafos w:p se separan con
 * saltos de linea; los metadatos opcionales se toman de docProps/core.xml.
 */
milector_error milector_docx_load(const char *path, milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_DOCX_H */
