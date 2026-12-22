#ifndef MILECTOR_ERROR_H
#define MILECTOR_ERROR_H

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Codigos de error comunes del nucleo de MiLectorC.
 *
 * MILECTOR_OK siempre vale 0, de modo que las funciones puedan usarse
 * tanto en comprobaciones explicitas como en sentencias de retorno directo.
 */
typedef enum milector_error
{
    MILECTOR_OK = 0,
    MILECTOR_ERR_MEMORY,           /* No se pudo reservar memoria.        */
    MILECTOR_ERR_IO,               /* Fallo generico de entrada/salida.    */
    MILECTOR_ERR_NOT_FOUND,        /* El recurso solicitado no existe.     */
    MILECTOR_ERR_INVALID_ARGUMENT, /* Argumento nulo o invalido.           */
    MILECTOR_ERR_BUFFER_TOO_SMALL, /* El destino no tiene capacidad.       */
    MILECTOR_ERR_DB_OPEN,          /* No se pudo abrir la base de datos.   */
    MILECTOR_ERR_DB_QUERY,         /* Error al ejecutar una consulta.      */
    MILECTOR_ERR_MIGRATION,        /* Fallo al aplicar migraciones.        */
    MILECTOR_ERR_FORMAT,           /* Formato de documento no valido.      */
    MILECTOR_ERR_UNSUPPORTED,      /* Operacion no soportada.              */
    MILECTOR_ERR_ALREADY_EXISTS,   /* El recurso ya existia.               */
    MILECTOR_ERR_PATH,             /* No se pudo resolver una ruta.        */
    MILECTOR_ERR_UNKNOWN           /* Error no clasificado.                */
} milector_error;

/* Devuelve una descripcion legible (en espanol) del codigo de error. */
const char *milector_error_message(milector_error error);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_ERROR_H */
