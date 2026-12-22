#include "../../include/milector/error.h"

const char *milector_error_message(milector_error error)
{
    switch (error)
    {
    case MILECTOR_OK:
        return "Operacion completada correctamente.";
    case MILECTOR_ERR_MEMORY:
        return "No se pudo reservar memoria.";
    case MILECTOR_ERR_IO:
        return "Fallo de entrada/salida.";
    case MILECTOR_ERR_NOT_FOUND:
        return "El recurso solicitado no existe.";
    case MILECTOR_ERR_INVALID_ARGUMENT:
        return "Argumento invalido.";
    case MILECTOR_ERR_BUFFER_TOO_SMALL:
        return "El buffer de destino es demasiado pequeno.";
    case MILECTOR_ERR_DB_OPEN:
        return "No se pudo abrir la base de datos.";
    case MILECTOR_ERR_DB_QUERY:
        return "Error al ejecutar una consulta en la base de datos.";
    case MILECTOR_ERR_MIGRATION:
        return "Fallo al aplicar las migraciones de la base de datos.";
    case MILECTOR_ERR_FORMAT:
        return "Formato de documento no valido.";
    case MILECTOR_ERR_UNSUPPORTED:
        return "Operacion no soportada.";
    case MILECTOR_ERR_ALREADY_EXISTS:
        return "El recurso ya existe.";
    case MILECTOR_ERR_PATH:
        return "No se pudo resolver la ruta.";
    case MILECTOR_ERR_UNKNOWN:
        break;
    }
    return "Error desconocido.";
}
