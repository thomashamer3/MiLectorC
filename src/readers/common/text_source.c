#if !defined(_WIN32)
#ifndef _FILE_OFFSET_BITS
#define _FILE_OFFSET_BITS 64
#endif
#endif

#include "milector/reader.h"

#include <stdlib.h>
#include <string.h>

static int seek_file(FILE *file, long long offset)
{
#if defined(_WIN32)
    return _fseeki64(file, offset, SEEK_SET) == 0 ? 0 : -1;
#else
    return fseeko(file, (off_t)offset, SEEK_SET) == 0 ? 0 : -1;
#endif
}

static long long file_size(FILE *file)
{
#if defined(_WIN32)
    return (long long)_ftelli64(file);
#else
    return (long long)ftello(file);
#endif
}

milector_error milector_source_open(milector_text_source *source,
                                    const char *path)
{
    if (source == NULL || path == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    memset(source, 0, sizeof *source);

    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

#if defined(_WIN32)
    if (_fseeki64(file, 0, SEEK_END) != 0)
#else
    if (fseeko(file, 0, SEEK_END) != 0)
#endif
    {
        fclose(file);
        return MILECTOR_ERR_IO;
    }

    long long size = file_size(file);
    if (size < 0)
    {
        fclose(file);
        return MILECTOR_ERR_IO;
    }
    if (seek_file(file, 0) != 0)
    {
        fclose(file);
        return MILECTOR_ERR_IO;
    }

    source->size = size;

    if (size <= MILECTOR_SOURCE_MEMORY_LIMIT)
    {
        size_t cap = (size_t)size + 1;
        unsigned char *buffer = malloc(cap);
        if (buffer == NULL)
        {
            fclose(file);
            return MILECTOR_ERR_MEMORY;
        }
        size_t read = fread(buffer, 1, (size_t)size, file);
        fclose(file);
        if (read != (size_t)size)
        {
            free(buffer);
            return MILECTOR_ERR_IO;
        }
        buffer[size] = '\0';
        source->memory = buffer;
        return MILECTOR_OK;
    }

    source->window = malloc(MILECTOR_SOURCE_WINDOW_SIZE);
    if (source->window == NULL)
    {
        fclose(file);
        return MILECTOR_ERR_MEMORY;
    }
    source->window_cap = MILECTOR_SOURCE_WINDOW_SIZE;
    source->window_start = 0;
    source->window_len = 0;
    source->file = file;
    return MILECTOR_OK;
}

void milector_source_close(milector_text_source *source)
{
    if (source == NULL)
    {
        return;
    }
    free((void *)source->memory);
    free(source->window);
    if (source->file != NULL)
    {
        fclose(source->file);
    }
    memset(source, 0, sizeof *source);
}

milector_error milector_source_adopt_memory(milector_text_source *source,
        unsigned char *data,
        long long size)
{
    if (source == NULL || data == NULL || size < 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    memset(source, 0, sizeof *source);
    source->memory = data;
    source->size = size;
    return MILECTOR_OK;
}

long long milector_source_size(const milector_text_source *source)
{
    return source != NULL ? source->size : 0;
}

static milector_error refill_window(milector_text_source *source,
                                    long long offset)
{
    if (seek_file(source->file, offset) != 0)
    {
        source->window_len = 0;
        return MILECTOR_ERR_IO;
    }
    size_t read = fread(source->window, 1, source->window_cap, source->file);
    source->window_start = offset;
    source->window_len = read;
    return MILECTOR_OK;
}

int milector_source_byte(milector_text_source *source, long long offset)
{
    if (source == NULL || offset < 0 || offset >= source->size)
    {
        return -1;
    }

    if (source->memory != NULL)
    {
        return source->memory[offset];
    }

    if (offset < source->window_start ||
            offset >= source->window_start + (long long)source->window_len)
    {
        if (refill_window(source, offset) != MILECTOR_OK)
        {
            return -1;
        }
    }
    return source->window[offset - source->window_start];
}
