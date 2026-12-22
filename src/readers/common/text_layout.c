#include "milector/text_layout.h"

#include <string.h>

/* ------------------------------------------------------------------ */
/* UTF-8                                                               */
/* ------------------------------------------------------------------ */

size_t milector_utf8_decode(const unsigned char *bytes, size_t size,
                            unsigned int *codepoint)
{
    if (bytes == NULL || size == 0)
    {
        return 0;
    }

    unsigned char c = bytes[0];
    if (c < 0x80)
    {
        *codepoint = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0)
    {
        if (size < 2 || (bytes[1] & 0xC0) != 0x80)
        {
            return 0;
        }
        *codepoint = ((unsigned int)(c & 0x1F) << 6) |
                     (unsigned int)(bytes[1] & 0x3F);
        return 2;
    }
    if ((c & 0xF0) == 0xE0)
    {
        if (size < 3 || (bytes[1] & 0xC0) != 0x80 ||
                (bytes[2] & 0xC0) != 0x80)
        {
            return 0;
        }
        *codepoint = ((unsigned int)(c & 0x0F) << 12) |
                     ((unsigned int)(bytes[1] & 0x3F) << 6) |
                     (unsigned int)(bytes[2] & 0x3F);
        return 3;
    }
    if ((c & 0xF8) == 0xF0)
    {
        if (size < 4 || (bytes[1] & 0xC0) != 0x80 ||
                (bytes[2] & 0xC0) != 0x80 || (bytes[3] & 0xC0) != 0x80)
        {
            return 0;
        }
        *codepoint = ((unsigned int)(c & 0x07) << 18) |
                     ((unsigned int)(bytes[1] & 0x3F) << 12) |
                     ((unsigned int)(bytes[2] & 0x3F) << 6) |
                     (unsigned int)(bytes[3] & 0x3F);
        return 4;
    }
    return 0;
}

int milector_utf8_char_width(unsigned int codepoint)
{
    if (codepoint == 0 || codepoint < 0x20 || codepoint == 0x7F)
    {
        return 0;
    }

    /* Marcas combinantes y caracteres de ancho cero. */
    if ((codepoint >= 0x0300 && codepoint <= 0x036F) ||
            (codepoint >= 0x0483 && codepoint <= 0x0489) ||
            (codepoint >= 0x1AB0 && codepoint <= 0x1AFF) ||
            (codepoint >= 0x1DC0 && codepoint <= 0x1DFF) ||
            (codepoint >= 0x200B && codepoint <= 0x200F) ||
            (codepoint >= 0x20D0 && codepoint <= 0x20FF) ||
            (codepoint >= 0xFE00 && codepoint <= 0xFE0F) ||
            (codepoint >= 0xFE20 && codepoint <= 0xFE2F))
    {
        return 0;
    }

    /* Caracteres de doble ancho (CJK, hangul, emoji). */
    if ((codepoint >= 0x1100 && codepoint <= 0x115F) ||
            (codepoint >= 0x2E80 && codepoint <= 0x303E) ||
            (codepoint >= 0x3041 && codepoint <= 0x33FF) ||
            (codepoint >= 0x3400 && codepoint <= 0x4DBF) ||
            (codepoint >= 0x4E00 && codepoint <= 0x9FFF) ||
            (codepoint >= 0xA000 && codepoint <= 0xA4CF) ||
            (codepoint >= 0xAC00 && codepoint <= 0xD7A3) ||
            (codepoint >= 0xF900 && codepoint <= 0xFAFF) ||
            (codepoint >= 0xFE30 && codepoint <= 0xFE4F) ||
            (codepoint >= 0xFF00 && codepoint <= 0xFF60) ||
            (codepoint >= 0xFFE0 && codepoint <= 0xFFE6) ||
            (codepoint >= 0x1F300 && codepoint <= 0x1FAFF) ||
            (codepoint >= 0x20000 && codepoint <= 0x3FFFD))
    {
        return 2;
    }

    return 1;
}

size_t milector_utf8_strwidth(const char *text)
{
    if (text == NULL)
    {
        return 0;
    }

    const unsigned char *bytes = (const unsigned char *)text;
    size_t size = strlen(text);
    size_t width = 0;
    size_t i = 0;

    while (i < size)
    {
        unsigned int codepoint = 0;
        size_t consumed = milector_utf8_decode(bytes + i, size - i, &codepoint);
        if (consumed == 0)
        {
            width += 1;
            i += 1;
        }
        else
        {
            width += (size_t)milector_utf8_char_width(codepoint);
            i += consumed;
        }
    }
    return width;
}

/* ------------------------------------------------------------------ */
/* Paginacion                                                          */
/* ------------------------------------------------------------------ */

typedef struct layout_buffer
{
    char *data;
    size_t cap;
    size_t len;
    int overflow;
} layout_buffer;

static void buffer_putc(layout_buffer *buffer, char c)
{
    if (buffer == NULL || buffer->data == NULL)
    {
        return;
    }
    if (buffer->len + 1 >= buffer->cap)
    {
        buffer->overflow = 1;
        return;
    }
    buffer->data[buffer->len++] = c;
}

static void buffer_put_byte(layout_buffer *buffer, int byte)
{
    if (byte >= 0)
    {
        buffer_putc(buffer, (char)byte);
    }
}

/*
 * Calcula la siguiente fila visual dentro de una linea logica. Devuelve el
 * fin visible de la fila y el offset de inicio de la fila siguiente. Ajusta
 * a columnas y evita cortar palabras cuando encuentra un espacio; nunca
 * parte una secuencia UTF-8.
 */
static void next_visual_row(milector_text_source *source, long long line_end,
                            long long pos, int columns, long long *row_end,
                            long long *next)
{
    long long p = pos;
    long long space_pos = -1;
    int col = 0;

    while (p < line_end)
    {
        int byte = milector_source_byte(source, p);
        int width;
        size_t advance;

        if (byte == '\t')
        {
            width = 8 - (col % 8);
            advance = 1;
        }
        else
        {
            unsigned char tmp[4];
            size_t tmp_len = 0;
            for (size_t k = 0; k < 4 && p + (long long)k < line_end; ++k)
            {
                tmp[tmp_len++] = (unsigned char)milector_source_byte(
                                     source, p + (long long)k);
            }
            unsigned int codepoint = 0;
            size_t consumed = milector_utf8_decode(tmp, tmp_len, &codepoint);
            if (consumed == 0)
            {
                width = 1;
                advance = 1;
            }
            else
            {
                width = milector_utf8_char_width(codepoint);
                advance = consumed;
            }
        }

        if (col + width > columns && col > 0)
        {
            if (byte == ' ')
            {
                *row_end = p;
                *next = p + 1;
                return;
            }
            if (space_pos >= 0)
            {
                *row_end = space_pos;
                *next = space_pos + 1;
                return;
            }
            *row_end = p;
            *next = p;
            return;
        }

        col += width;
        if (byte == ' ')
        {
            space_pos = p;
        }
        p += (long long)advance;
    }

    *row_end = line_end;
    *next = line_end;
}

static milector_error render_page(milector_text_source *source,
                                  long long start_offset, int columns,
                                  int rows, layout_buffer *out,
                                  long long *out_next_offset, int *out_eof)
{
    long long size = source->size;
    long long cur = start_offset;

    if (cur < 0)
    {
        cur = 0;
    }
    if (cur > size)
    {
        cur = size;
    }

    /* Omite el BOM UTF-8 al inicio del documento. */
    if (cur == 0 && size >= 3 && source->memory != NULL &&
            source->memory[0] == 0xEF && source->memory[1] == 0xBB &&
            source->memory[2] == 0xBF)
    {
        cur = 3;
    }

    int rows_done = 0;
    int eof = 0;

    while (rows_done < rows)
    {
        if (cur >= size)
        {
            eof = 1;
            break;
        }

        long long raw = cur;
        while (raw < size && milector_source_byte(source, raw) != '\n')
        {
            raw++;
        }
        int has_newline = raw < size;
        long long line_end = raw;
        if (line_end > cur &&
                milector_source_byte(source, line_end - 1) == '\r')
        {
            line_end--;
        }

        if (cur == line_end)
        {
            buffer_putc(out, '\n');
            rows_done++;
            cur = has_newline ? raw + 1 : size;
            if (cur >= size)
            {
                eof = 1;
            }
            continue;
        }

        long long p = cur;
        while (p < line_end && rows_done < rows)
        {
            long long row_end;
            long long next;
            next_visual_row(source, line_end, p, columns, &row_end, &next);

            for (long long i = p; i < row_end; ++i)
            {
                buffer_put_byte(out, milector_source_byte(source, i));
            }
            buffer_putc(out, '\n');
            rows_done++;

            p = row_end < line_end ? next : line_end;

            if (rows_done >= rows)
            {
                break;
            }
        }

        if (rows_done >= rows)
        {
            cur = p < line_end ? p : (has_newline ? raw + 1 : size);
            break;
        }

        cur = has_newline ? raw + 1 : size;
        if (cur >= size)
        {
            eof = 1;
            break;
        }
    }

    if (cur >= size)
    {
        eof = 1;
    }
    if (out != NULL)
    {
        if (out->len < out->cap)
        {
            out->data[out->len] = '\0';
        }
        else if (out->cap > 0)
        {
            out->data[out->cap - 1] = '\0';
            out->overflow = 1;
        }
    }

    if (out_eof != NULL)
    {
        *out_eof = eof;
    }
    if (out_next_offset != NULL)
    {
        *out_next_offset = cur;
    }

    if (out != NULL && out->overflow)
    {
        return MILECTOR_ERR_BUFFER_TOO_SMALL;
    }
    return MILECTOR_OK;
}

milector_error milector_layout_page(milector_text_source *source,
                                    long long start_offset, int columns,
                                    int rows, char *buffer, size_t buffer_size,
                                    long long *out_next_offset, int *out_eof)
{
    if (source == NULL || buffer == NULL || buffer_size == 0 || columns <= 0 ||
            rows <= 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    layout_buffer out = { buffer, buffer_size, 0, 0 };
    return render_page(source, start_offset, columns, rows, &out,
                       out_next_offset, out_eof);
}

milector_error milector_layout_find_last(milector_text_source *source,
        int columns, int rows,
        long long *out_start)
{
    if (source == NULL || out_start == NULL || columns <= 0 || rows <= 0)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    long long cur = 0;
    long long last = 0;
    int eof = 0;

    while (!eof)
    {
        last = cur;
        long long next = cur;
        milector_error err = render_page(source, cur, columns, rows, NULL, &next,
                                         &eof);
        if (err != MILECTOR_OK)
        {
            return err;
        }
        if (eof || next <= cur)
        {
            break;
        }
        cur = next;
    }

    *out_start = last;
    return MILECTOR_OK;
}
