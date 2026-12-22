#ifndef MILECTOR_TUI_H
#define MILECTOR_TUI_H

#include "milector/error.h"
#include "milector/library.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Ejecuta el menu interactivo de la biblioteca hasta que el usuario sale. */
milector_error milector_tui_run(milector_library *library);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_TUI_H */
