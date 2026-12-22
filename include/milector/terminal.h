#ifndef MILECTOR_TERMINAL_H
#define MILECTOR_TERMINAL_H

#include "milector/error.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct milector_terminal_size
{
    int columns;
    int rows;
} milector_terminal_size;

/* Teclas normalizadas que entiende la interfaz de consola. */
typedef enum milector_key
{
    MILECTOR_KEY_NONE = 0,
    MILECTOR_KEY_CHAR, /* Caracter imprimible; ver last_char(). */
    MILECTOR_KEY_ENTER,
    MILECTOR_KEY_BACKSPACE,
    MILECTOR_KEY_DELETE,
    MILECTOR_KEY_ESCAPE,
    MILECTOR_KEY_UP,
    MILECTOR_KEY_DOWN,
    MILECTOR_KEY_LEFT,
    MILECTOR_KEY_RIGHT,
    MILECTOR_KEY_HOME,
    MILECTOR_KEY_END,
    MILECTOR_KEY_PAGE_UP,
    MILECTOR_KEY_PAGE_DOWN,
    MILECTOR_KEY_EOF,
    MILECTOR_KEY_UNKNOWN
} milector_key;

/* Prepara la terminal (habilita secuencias ANSI en Windows). */
void milector_terminal_init(void);

/* Indica si la entrada estandar es una terminal interactiva. */
int milector_terminal_is_interactive(void);

/* Restaura el estado de la terminal. */
void milector_terminal_shutdown(void);

/* Obtiene filas y columnas; usa 80x24 como respaldo. */
milector_error milector_terminal_size_get(milector_terminal_size *out);

/* Espera una tecla y devuelve su accion normalizada. */
milector_key milector_terminal_read_key(void);

/* Ultimo caracter leido cuando read_key devolvio MILECTOR_KEY_CHAR. */
int milector_terminal_last_char(void);

/* Limpia la pantalla y situa el cursor al inicio. */
void milector_terminal_clear(void);

/* Mueve el cursor a la esquina superior izquierda sin limpiar. */
void milector_terminal_home(void);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_TERMINAL_H */
