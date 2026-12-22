#ifndef MILECTOR_FORMAT_H
#define MILECTOR_FORMAT_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Identifica el formato de un documento a partir de su contenido (firma y
 * estructura) y, como respaldo, de su extension. Devuelve una cadena estable
 * en minusculas: "txt", "md", "epub", "pdf", "html", "docx", "odt", "rtf",
 * "fb2" o "unknown".
 *
 * data apunta a los primeros bytes del archivo y size indica cuantos son
 * validos. La funcion nunca escribe fuera de esos limites.
 */
const char *milector_detect_format(const char *path,
                                   const unsigned char *data,
                                   size_t size);

/* Extension convencional (sin punto) asociada a un formato identificado. */
const char *milector_format_extension(const char *format);

/*
 * Indica si un formato identificado tiene un motor de lectura disponible
 * (txt, csv, md, epub, pdf, html, docx, odt, rtf). Devuelve 0 para "unknown",
 * "bin" o formatos aun no soportados.
 */
int milector_format_is_supported(const char *format);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_FORMAT_H */
