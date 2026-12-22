#include "milector/unzip.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/inflate.h"

#define ZIP_LOCAL_SIG 0x04034b50u
#define ZIP_CENTRAL_SIG 0x02014b50u
#define ZIP_EOCD_SIG 0x06054b50u

/*
 * Limite de expansion de una entrada ZIP. Evita que un contenedor malicioso
 * declare un tamano sin comprimir desmesurado (seccion 9 del SDD).
 */
#define ZIP_MAX_UNCOMPRESSED (256ULL * 1024ULL * 1024ULL)

typedef struct
{
    char *name;
    unsigned short method;
    unsigned long long comp_size;
    unsigned long long uncomp_size;
    unsigned long long local_offset;
} zip_entry;

struct milector_zip
{
    unsigned char *data;
    size_t size;
    zip_entry *entries;
    size_t count;
};

static unsigned short rd16(const unsigned char *p)
{
    return (unsigned short)(p[0] | ((unsigned short)p[1] << 8));
}

static unsigned long rd32(const unsigned char *p)
{
    return (unsigned long)p[0] | ((unsigned long)p[1] << 8) |
           ((unsigned long)p[2] << 16) | ((unsigned long)p[3] << 24);
}

static int read_file(const char *path, unsigned char **out_data,
                     size_t *out_size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return -1;
    }
    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        return -1;
    }
    long size = ftell(file);
    if (size < 0)
    {
        fclose(file);
        return -1;
    }
    rewind(file);

    unsigned char *data = malloc((size_t)size);
    if (data == NULL)
    {
        fclose(file);
        return -1;
    }
    if (size > 0 && fread(data, 1, (size_t)size, file) != (size_t)size)
    {
        free(data);
        fclose(file);
        return -1;
    }
    fclose(file);
    *out_data = data;
    *out_size = (size_t)size;
    return 0;
}

static long find_eocd(const unsigned char *data, size_t size)
{
    if (size < 22)
    {
        return -1;
    }
    size_t max_back = size < 65557 ? size : 65557;
    for (size_t i = size - 22 + 1; i-- > size - max_back;)
    {
        if (rd32(data + i) == ZIP_EOCD_SIG)
        {
            return (long)i;
        }
        if (i == 0)
        {
            break;
        }
    }
    return -1;
}

milector_error milector_zip_open(const char *path, milector_zip **out_zip)
{
    if (path == NULL || out_zip == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    unsigned char *data = NULL;
    size_t size = 0;
    if (read_file(path, &data, &size) != 0)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    long eocd = find_eocd(data, size);
    if (eocd < 0)
    {
        free(data);
        return MILECTOR_ERR_FORMAT;
    }

    const unsigned char *dir = data + eocd;
    unsigned short total = rd16(dir + 10);
    unsigned long central_offset = rd32(dir + 16);

    milector_zip *zip = calloc(1, sizeof *zip);
    if (zip == NULL)
    {
        free(data);
        return MILECTOR_ERR_MEMORY;
    }
    zip->data = data;
    zip->size = size;

    zip->entries = calloc(total > 0 ? total : 1, sizeof *zip->entries);
    if (zip->entries == NULL)
    {
        free(data);
        free(zip);
        return MILECTOR_ERR_MEMORY;
    }

    size_t pos = central_offset;
    while (pos + 46 <= size && zip->count < total)
    {
        if (rd32(data + pos) != ZIP_CENTRAL_SIG)
        {
            break;
        }
        unsigned short method = rd16(data + pos + 10);
        unsigned long comp = rd32(data + pos + 20);
        unsigned long uncomp = rd32(data + pos + 24);
        unsigned short name_len = rd16(data + pos + 28);
        unsigned short extra_len = rd16(data + pos + 30);
        unsigned short comment_len = rd16(data + pos + 32);
        unsigned long local = rd32(data + pos + 42);

        if (pos + 46 + name_len > size)
        {
            break;
        }

        char *name = malloc((size_t)name_len + 1);
        if (name == NULL)
        {
            break;
        }
        memcpy(name, data + pos + 46, name_len);
        name[name_len] = '\0';

        zip_entry *entry = &zip->entries[zip->count];
        entry->name = name;
        entry->method = method;
        entry->comp_size = comp;
        entry->uncomp_size = uncomp;
        entry->local_offset = local;
        zip->count++;

        pos += 46 + name_len + extra_len + comment_len;
    }

    if (zip->count == 0)
    {
        milector_zip_close(zip);
        return MILECTOR_ERR_FORMAT;
    }

    *out_zip = zip;
    return MILECTOR_OK;
}

void milector_zip_close(milector_zip *zip)
{
    if (zip == NULL)
    {
        return;
    }
    for (size_t i = 0; i < zip->count; ++i)
    {
        free(zip->entries[i].name);
    }
    free(zip->entries);
    free(zip->data);
    free(zip);
}

size_t milector_zip_count(const milector_zip *zip)
{
    return zip != NULL ? zip->count : 0;
}

const char *milector_zip_name(const milector_zip *zip, size_t index)
{
    if (zip == NULL || index >= zip->count)
    {
        return NULL;
    }
    return zip->entries[index].name;
}

milector_error milector_zip_read_index(const milector_zip *zip, size_t index,
                                       unsigned char **out_data,
                                       size_t *out_size)
{
    if (zip == NULL || index >= zip->count || out_data == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    const zip_entry *entry = &zip->entries[index];
    unsigned long long local = entry->local_offset;
    if (local + 30 > zip->size || rd32(zip->data + local) != ZIP_LOCAL_SIG)
    {
        return MILECTOR_ERR_FORMAT;
    }

    unsigned short name_len = rd16(zip->data + local + 26);
    unsigned short extra_len = rd16(zip->data + local + 28);
    unsigned long long data_offset = local + 30 + name_len + extra_len;
    if (data_offset + entry->comp_size > zip->size)
    {
        return MILECTOR_ERR_FORMAT;
    }

    size_t uncomp = (size_t)entry->uncomp_size;
    if (entry->uncomp_size > ZIP_MAX_UNCOMPRESSED)
    {
        return MILECTOR_ERR_UNSUPPORTED;
    }
    unsigned char *buffer = malloc(uncomp + 1);
    if (buffer == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }

    if (entry->method == 0)
    {
        if (entry->comp_size != entry->uncomp_size)
        {
            free(buffer);
            return MILECTOR_ERR_FORMAT;
        }
        memcpy(buffer, zip->data + data_offset, uncomp);
    }
    else if (entry->method == 8)
    {
        size_t written = 0;
        milector_error err = milector_inflate(zip->data + data_offset,
                                              (size_t)entry->comp_size, buffer,
                                              uncomp, &written);
        if (err != MILECTOR_OK || written != uncomp)
        {
            free(buffer);
            return MILECTOR_ERR_FORMAT;
        }
    }
    else
    {
        free(buffer);
        return MILECTOR_ERR_UNSUPPORTED;
    }

    buffer[uncomp] = '\0';
    *out_data = buffer;
    if (out_size != NULL)
    {
        *out_size = uncomp;
    }
    return MILECTOR_OK;
}

milector_error milector_zip_read(const milector_zip *zip, const char *name,
                                 unsigned char **out_data, size_t *out_size)
{
    if (zip == NULL || name == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    for (size_t i = 0; i < zip->count; ++i)
    {
        if (strcmp(zip->entries[i].name, name) == 0)
        {
            return milector_zip_read_index(zip, i, out_data, out_size);
        }
    }
    return MILECTOR_ERR_NOT_FOUND;
}
