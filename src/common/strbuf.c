#include "milector/strbuf.h"

#include <stdlib.h>
#include <string.h>

void milector_strbuf_init(milector_strbuf *buffer)
{
    if (buffer != NULL)
    {
        buffer->data = NULL;
        buffer->len = 0;
        buffer->cap = 0;
    }
}

void milector_strbuf_free(milector_strbuf *buffer)
{
    if (buffer == NULL)
    {
        return;
    }
    free(buffer->data);
    buffer->data = NULL;
    buffer->len = 0;
    buffer->cap = 0;
}

static milector_error ensure_capacity(milector_strbuf *buffer, size_t extra)
{
    if (buffer->len + extra + 1 <= buffer->cap)
    {
        return MILECTOR_OK;
    }
    size_t next = buffer->cap == 0 ? 256 : buffer->cap;
    while (next < buffer->len + extra + 1)
    {
        if (next > (size_t)-1 / 2)
        {
            return MILECTOR_ERR_MEMORY;
        }
        next *= 2;
    }
    char *grown = realloc(buffer->data, next);
    if (grown == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }
    buffer->data = grown;
    buffer->cap = next;
    return MILECTOR_OK;
}

milector_error milector_strbuf_putc(milector_strbuf *buffer, char c)
{
    if (buffer == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    milector_error err = ensure_capacity(buffer, 1);
    if (err != MILECTOR_OK)
    {
        return err;
    }
    buffer->data[buffer->len++] = c;
    buffer->data[buffer->len] = '\0';
    return MILECTOR_OK;
}

milector_error milector_strbuf_put(milector_strbuf *buffer, const char *text,
                                   size_t size)
{
    if (buffer == NULL || (text == NULL && size > 0))
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    milector_error err = ensure_capacity(buffer, size);
    if (err != MILECTOR_OK)
    {
        return err;
    }
    if (size > 0)
    {
        memcpy(buffer->data + buffer->len, text, size);
        buffer->len += size;
    }
    buffer->data[buffer->len] = '\0';
    return MILECTOR_OK;
}

milector_error milector_strbuf_puts(milector_strbuf *buffer, const char *text)
{
    return milector_strbuf_put(buffer, text,
                               text != NULL ? strlen(text) : 0);
}

char *milector_strbuf_detach(milector_strbuf *buffer, size_t *out_size)
{
    if (buffer == NULL)
    {
        return NULL;
    }
    if (buffer->data == NULL)
    {
        char *empty = malloc(1);
        if (empty != NULL)
        {
            empty[0] = '\0';
        }
        if (out_size != NULL)
        {
            *out_size = 0;
        }
        return empty;
    }
    char *data = buffer->data;
    if (out_size != NULL)
    {
        *out_size = buffer->len;
    }
    buffer->data = NULL;
    buffer->len = 0;
    buffer->cap = 0;
    return data;
}
