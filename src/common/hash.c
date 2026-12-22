#include "milector/hash.h"

#include <stdio.h>
#include <string.h>

#define FNV_OFFSET_BASIS 14695981039346656037ULL
#define FNV_PRIME 1099511628211ULL

void milector_hash_init(milector_hash *hash)
{
    if (hash != NULL)
    {
        hash->value = FNV_OFFSET_BASIS;
    }
}

void milector_hash_update(milector_hash *hash, const void *data, size_t size)
{
    if (hash == NULL || data == NULL)
    {
        return;
    }
    const unsigned char *bytes = data;
    unsigned long long value = hash->value;
    for (size_t i = 0; i < size; ++i)
    {
        value ^= (unsigned long long)bytes[i];
        value *= FNV_PRIME;
    }
    hash->value = value;
}

unsigned long long milector_hash_value(const milector_hash *hash)
{
    return hash != NULL ? hash->value : 0;
}

void milector_hash_hex(const milector_hash *hash, char *out, size_t size)
{
    static const char digits[] = "0123456789abcdef";
    if (out == NULL || size == 0)
    {
        return;
    }
    if (size < MILECTOR_HASH_HEX_MAX)
    {
        out[0] = '\0';
        return;
    }
    unsigned long long value = milector_hash_value(hash);
    for (int i = 15; i >= 0; --i)
    {
        out[i] = digits[value & 0xFULL];
        value >>= 4;
    }
    out[16] = '\0';
}

milector_error milector_hash_file(const char *path, milector_hash *out_hash,
                                  long long *out_size)
{
    if (path == NULL || out_hash == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    milector_hash hash;
    milector_hash_init(&hash);

    unsigned char buffer[65536];
    long long total = 0;
    size_t read;
    while ((read = fread(buffer, 1, sizeof buffer, file)) > 0)
    {
        milector_hash_update(&hash, buffer, read);
        total += (long long)read;
    }

    int failed = ferror(file);
    fclose(file);

    if (failed)
    {
        return MILECTOR_ERR_IO;
    }

    *out_hash = hash;
    if (out_size != NULL)
    {
        *out_size = total;
    }
    return MILECTOR_OK;
}
