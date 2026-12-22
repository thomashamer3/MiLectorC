#ifndef MILECTOR_COLLECTION_H
#define MILECTOR_COLLECTION_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define MILECTOR_COLLECTION_NAME_MAX 128
#define MILECTOR_COLLECTION_DESC_MAX 512

/* Coleccion creada por el usuario (tabla collections). */
typedef struct milector_collection
{
    long long id;
    char name[MILECTOR_COLLECTION_NAME_MAX];
    char description[MILECTOR_COLLECTION_DESC_MAX];
} milector_collection;

/* Callback invocado al recorrer colecciones. */
typedef void (*milector_collection_callback)(const milector_collection *c,
        void *user_data);

#ifdef __cplusplus
}
#endif

#endif /* MILECTOR_COLLECTION_H */
