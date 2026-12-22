#ifndef MILECTOR_HTML_TEXT_H
#define MILECTOR_HTML_TEXT_H

#include <stddef.h>

#include "milector/error.h"
#include "milector/strbuf.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Decodifica una entidad HTML/XML (nombrada o numerica) que comienza en s,
 * de la que se conocen len bytes. Escribe el resultado UTF-8 en out (hasta
 * out_cap bytes) y devuelve cuantos bytes escribio. consumed recibe cuantos
 * bytes de entrada se consumieron. Devuelve 0 si no es una entidad valida.
 */
size_t milector_html_decode_entity(const char *s, size_t len, size_t *consumed,
                                   char *out, size_t out_cap);

/*
 * Convierte HTML, XHTML o XML a texto plano apto para la terminal. Inserta
 * saltos de linea en los elementos de bloque, decodifica entidades, colapsa
 * espacios repetidos y descarta el contenido de script, style y head.
 *
 * Es el extractor comun que comparten los lectores HTML, EPUB, DOCX, ODT y
 * FB2; no conoce el formato contenedor, solo el marcado.
 */
void milector_html_to_text(const char *data, size_t len, milector_strbuf *out);

/*
 * Extrae el texto del primer elemento <tag>...</tag> del documento, con las
 * entidades decodificadas y los espacios recortados. Devuelve 1 si lo
 * encontro y copio texto no vacio en out. Pensado para metadatos sencillos
 * como <title>, <dc:title> o <dc:creator>.
 */
int milector_xml_tag_text(const char *xml, size_t len, const char *tag,
                          char *out, size_t out_size);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_HTML_TEXT_H */
