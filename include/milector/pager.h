#ifndef MILECTOR_PAGER_H
#define MILECTOR_PAGER_H

#include "milector/book.h"
#include "milector/error.h"
#include "milector/library.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Opciones del lector paginado. Los campos a 0 se calculan automaticamente. */
typedef struct milector_pager_options
{
    int once;            /* Renderiza una sola pagina y termina.            */
    int has_start;       /* 1 si start_offset es valido.                    */
    long long start_offset;
    int width;           /* Ancho en columnas (0 = terminal).               */
    int height;          /* Alto en filas (0 = terminal).                   */
} milector_pager_options;

/*
 * Abre y muestra un documento con paginacion adaptativa. Gestiona la
 * navegacion por paginas y capitulos y persiste el progreso al salir.
 */
milector_error milector_pager_run(milector_library *library,
                                  const milector_book *book,
                                  const milector_pager_options *options);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_PAGER_H */
