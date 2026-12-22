#ifndef MILECTOR_READER_H
#define MILECTOR_READER_H

#include <stddef.h>
#include <stdio.h>

#include "milector/book.h"
#include "milector/error.h"
#include "milector/paths.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Limite a partir del cual la fuente deja de cargarse entera en memoria. */
#define MILECTOR_SOURCE_MEMORY_LIMIT (64LL * 1024 * 1024)
/* Tamano de la ventana de lectura para archivos grandes. */
#define MILECTOR_SOURCE_WINDOW_SIZE (64u * 1024u)
#define MILECTOR_READER_FORMAT_MAX 32
#define MILECTOR_CHAPTER_TITLE_MAX 160

/*
 * Fuente de bytes de un documento. Si el archivo es pequeno se carga
 * completo en memoria; si es grande se lee por ventanas bajo demanda, de
 * modo que no hace falta mantener todo el contenido en RAM.
 */
typedef struct milector_text_source
{
    const unsigned char *memory; /* Contenido completo o NULL.          */
    FILE *file;                  /* Archivo abierto (modo ventana).     */
    long long size;              /* Tamano total en bytes.              */
    unsigned char *window;       /* Buffer de la ventana actual.        */
    long long window_start;      /* Offset del inicio de la ventana.    */
    size_t window_len;           /* Bytes validos en la ventana.        */
    size_t window_cap;           /* Capacidad reservada para la ventana.*/
} milector_text_source;

/* Abre una fuente de bytes en modo lectura. */
milector_error milector_source_open(milector_text_source *source,
                                    const char *path);

/*
 * Adopta un buffer en memoria (reservado con malloc) como fuente de bytes.
 * La fuente liberara el buffer al cerrarse.
 */
milector_error milector_source_adopt_memory(milector_text_source *source,
        unsigned char *data,
        long long size);

/* Cierra la fuente y libera los recursos asociados. */
void milector_source_close(milector_text_source *source);

/* Tamano total de la fuente en bytes. */
long long milector_source_size(const milector_text_source *source);

/* Devuelve el byte en offset, o -1 si esta fuera de rango. */
int milector_source_byte(milector_text_source *source, long long offset);

/*
 * Lector de documentos. Admite contenido textual (TXT y CSV), Markdown,
 * EPUB, PDF, HTML, DOCX, ODT, RTF y FB2. Los formatos binarios o contenedores
 * que aun no tienen motor devuelven MILECTOR_ERR_UNSUPPORTED.
 */
typedef struct milector_chapter
{
    char title[MILECTOR_CHAPTER_TITLE_MAX];
    long long offset;
} milector_chapter;

typedef struct milector_reader
{
    milector_text_source source;
    char format[MILECTOR_READER_FORMAT_MAX];
    char path[MILECTOR_PATH_MAX];
    milector_chapter *chapters;
    size_t chapter_count;
    char title[MILECTOR_BOOK_TITLE_MAX];
    char author[MILECTOR_BOOK_AUTHOR_MAX];
    char language[16];
    /*
     * 1 cuando cada capitulo representa una pagina original que debe
     * respetarse (por ejemplo, PDF). La interfaz mostrara una pagina por
     * unidad de navegacion en lugar de refluir el contenido entre capitulos.
     */
    int fixed_pages;
} milector_reader;

/*
 * Abre un documento para lectura. Devuelve MILECTOR_ERR_UNSUPPORTED si el
 * formato detectado todavia no tiene motor de lectura.
 */
milector_error milector_reader_open(const char *path,
                                    milector_reader **out_reader);

/* Cierra y libera un lector. */
void milector_reader_free(milector_reader *reader);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_READER_H */
