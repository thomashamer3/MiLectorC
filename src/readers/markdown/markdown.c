#include "milector/markdown.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/strbuf.h"
#include "milector/text_layout.h"

static void put_codepoint(milector_strbuf *out, unsigned int cp,
                          char *buffer, size_t *written)
{
    if (cp < 0x80)
    {
        buffer[0] = (char)cp;
        *written = 1;
    }
    else if (cp < 0x800)
    {
        buffer[0] = (char)(0xC0 | (cp >> 6));
        buffer[1] = (char)(0x80 | (cp & 0x3F));
        *written = 2;
    }
    else if (cp < 0x10000)
    {
        buffer[0] = (char)(0xE0 | (cp >> 12));
        buffer[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buffer[2] = (char)(0x80 | (cp & 0x3F));
        *written = 3;
    }
    else
    {
        buffer[0] = (char)(0xF0 | (cp >> 18));
        buffer[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        buffer[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        buffer[3] = (char)(0x80 | (cp & 0x3F));
        *written = 4;
    }
    (void)out;
}

/* Decodifica una entidad HTML a partir de '&'. Devuelve bytes escritos. */
static size_t decode_entity(const char *s, size_t len, size_t *consumed,
                            char *out, size_t out_cap)
{
    if (len < 3 || s[0] != '&')
    {
        return 0;
    }

    size_t end = 1;
    while (end < len && end < 12 && s[end] != ';')
    {
        end++;
    }
    if (end >= len || s[end] != ';')
    {
        return 0;
    }

    unsigned int cp = 0;
    int found = 0;

    if (s[1] == '#')
    {
        int hex = (end > 2 && (s[2] == 'x' || s[2] == 'X'));
        size_t start = hex ? 3 : 2;
        unsigned int value = 0;
        int any = 0;
        for (size_t i = start; i < end; i++)
        {
            int digit;
            if (hex)
            {
                int c = s[i];
                if (c >= '0' && c <= '9') digit = c - '0';
                else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
                else return 0;
            }
            else
            {
                if (!isdigit((unsigned char)s[i])) return 0;
                digit = s[i] - '0';
            }
            value = value * (hex ? 16u : 10u) + (unsigned int)digit;
            any = 1;
        }
        if (any)
        {
            cp = value;
            found = 1;
        }
    }
    else
    {
        struct
        {
            const char *name;
            const char *value;
        } table[] =
        {
            { "amp", "&" }, { "lt", "<" },  { "gt", ">" },
            { "quot", "\"" }, { "apos", "'" }, { "nbsp", " " },
        };
        for (size_t i = 0; i < sizeof table / sizeof table[0]; ++i)
        {
            size_t nlen = strlen(table[i].name);
            if (nlen == end - 1 && strncmp(s + 1, table[i].name, nlen) == 0)
            {
                size_t vlen = strlen(table[i].value);
                if (vlen <= out_cap)
                {
                    memcpy(out, table[i].value, vlen);
                    *consumed = end + 1;
                    return vlen;
                }
                return 0;
            }
        }
    }

    if (!found)
    {
        return 0;
    }

    char encoded[4];
    size_t written = 0;
    put_codepoint(NULL, cp, encoded, &written);
    if (written > out_cap)
    {
        return 0;
    }
    memcpy(out, encoded, written);
    *consumed = end + 1;
    return written;
}

static void render_inline(milector_strbuf *out, const char *s, size_t n)
{
    size_t i = 0;
    while (i < n)
    {
        char c = s[i];

        if (c == '\\' && i + 1 < n)
        {
            milector_strbuf_putc(out, s[i + 1]);
            i += 2;
            continue;
        }
        if (c == '`')
        {
            size_t j = i + 1;
            while (j < n && s[j] != '`')
            {
                j++;
            }
            if (j < n)
            {
                milector_strbuf_put(out, s + i + 1, j - (i + 1));
                i = j + 1;
            }
            else
            {
                milector_strbuf_putc(out, c);
                i++;
            }
            continue;
        }
        if (c == '!' && i + 1 < n && s[i + 1] == '[')
        {
            size_t j;
            size_t close = 0;
            for (j = i + 2; j < n; j++)
            {
                if (s[j] == ']')
                {
                    close = j;
                    break;
                }
            }
            if (close != 0)
            {
                milector_strbuf_put(out, s + i + 2, close - (i + 2));
                j = close + 1;
                if (j < n && s[j] == '(')
                {
                    size_t k = j + 1;
                    while (k < n && s[k] != ')')
                    {
                        k++;
                    }
                    if (k < n)
                    {
                        j = k + 1;
                    }
                }
                i = j;
                continue;
            }
        }
        if (c == '[')
        {
            size_t j;
            size_t close = 0;
            for (j = i + 1; j < n; j++)
            {
                if (s[j] == ']')
                {
                    close = j;
                    break;
                }
            }
            if (close != 0)
            {
                milector_strbuf_put(out, s + i + 1, close - (i + 1));
                j = close + 1;
                if (j < n && s[j] == '(')
                {
                    size_t k = j + 1;
                    while (k < n && s[k] != ')')
                    {
                        k++;
                    }
                    if (k < n)
                    {
                        j = k + 1;
                    }
                }
                i = j;
                continue;
            }
        }
        if (c == '*')
        {
            i++;
            continue;
        }
        if (c == '_')
        {
            if (i + 1 < n && s[i + 1] == '_')
            {
                i += 2;
            }
            else
            {
                milector_strbuf_putc(out, '_');
                i++;
            }
            continue;
        }
        if (c == '~' && i + 1 < n && s[i + 1] == '~')
        {
            i += 2;
            continue;
        }
        if (c == '<')
        {
            size_t k = i + 1;
            while (k < n && s[k] != '>')
            {
                k++;
            }
            if (k < n)
            {
                i = k + 1;
                continue;
            }
        }
        if (c == '&')
        {
            char decoded[8];
            size_t consumed = 0;
            size_t written = decode_entity(s + i, n - i, &consumed, decoded,
                                           sizeof decoded);
            if (written > 0)
            {
                milector_strbuf_put(out, decoded, written);
                i += consumed;
                continue;
            }
        }
        milector_strbuf_putc(out, c);
        i++;
    }
}

static int is_horizontal_rule(const char *line, size_t len)
{
    char marker = 0;
    int count = 0;
    for (size_t i = 0; i < len; ++i)
    {
        char c = line[i];
        if (c == ' ' || c == '\t')
        {
            continue;
        }
        if (c != '-' && c != '*' && c != '_')
        {
            return 0;
        }
        if (marker == 0)
        {
            marker = c;
        }
        else if (c != marker)
        {
            return 0;
        }
        count++;
    }
    return count >= 3;
}

static void render(milector_strbuf *out, const char *input, size_t len)
{
    size_t i = 0;
    int in_fence = 0;

    while (i < len)
    {
        size_t end = i;
        while (end < len && input[end] != '\n')
        {
            end++;
        }
        size_t line_len = end - i;
        if (line_len > 0 && input[i + line_len - 1] == '\r')
        {
            line_len--;
        }
        const char *line = input + i;

        if (line_len >= 3 &&
                ((line[0] == '`' && line[1] == '`' && line[2] == '`') ||
                 (line[0] == '~' && line[1] == '~' && line[2] == '~')))
        {
            in_fence = !in_fence;
            i = end + 1;
            continue;
        }

        if (in_fence)
        {
            milector_strbuf_put(out, line, line_len);
            milector_strbuf_putc(out, '\n');
            i = end + 1;
            continue;
        }

        if (line_len == 0)
        {
            milector_strbuf_putc(out, '\n');
            i = end + 1;
            continue;
        }

        size_t heading = 0;
        while (heading < line_len && line[heading] == '#')
        {
            heading++;
        }
        if (heading >= 1 && heading <= 6 && heading < line_len &&
                line[heading] == ' ')
        {
            const char *content = line + heading + 1;
            size_t clen = line_len - (heading + 1);
            while (clen > 0 && content[clen - 1] == '#')
            {
                clen--;
            }
            while (clen > 0 && content[clen - 1] == ' ')
            {
                clen--;
            }
            milector_strbuf scratch;
            milector_strbuf_init(&scratch);
            render_inline(&scratch, content, clen);
            const char *text = scratch.data != NULL ? scratch.data : "";
            milector_strbuf_puts(out, text);
            milector_strbuf_putc(out, '\n');
            if (heading <= 2)
            {
                size_t width = milector_utf8_strwidth(text);
                char underline = heading == 1 ? '=' : '-';
                for (size_t k = 0; k < width; ++k)
                {
                    milector_strbuf_putc(out, underline);
                }
                milector_strbuf_putc(out, '\n');
            }
            milector_strbuf_putc(out, '\n');
            milector_strbuf_free(&scratch);
            i = end + 1;
            continue;
        }

        if (is_horizontal_rule(line, line_len))
        {
            milector_strbuf_puts(out, "----------\n");
            i = end + 1;
            continue;
        }

        if (line[0] == '>')
        {
            size_t k = 1;
            if (k < line_len && line[k] == ' ')
            {
                k++;
            }
            milector_strbuf_puts(out, "  ");
            render_inline(out, line + k, line_len - k);
            milector_strbuf_putc(out, '\n');
            i = end + 1;
            continue;
        }

        if (line_len >= 2 && (line[0] == '-' || line[0] == '*' ||
                              line[0] == '+') &&
                line[1] == ' ')
        {
            milector_strbuf_puts(out, "\xE2\x80\xA2 ");
            render_inline(out, line + 2, line_len - 2);
            milector_strbuf_putc(out, '\n');
            i = end + 1;
            continue;
        }

        size_t digits = 0;
        while (digits < line_len && isdigit((unsigned char)line[digits]))
        {
            digits++;
        }
        if (digits > 0 && digits + 1 < line_len &&
                (line[digits] == '.' || line[digits] == ')') &&
                line[digits + 1] == ' ')
        {
            render_inline(out, line, digits);
            milector_strbuf_puts(out, ". ");
            render_inline(out, line + digits + 2, line_len - (digits + 2));
            milector_strbuf_putc(out, '\n');
            i = end + 1;
            continue;
        }

        render_inline(out, line, line_len);
        milector_strbuf_putc(out, '\n');
        i = end + 1;
    }
}

milector_error milector_markdown_render(const char *input, size_t input_len,
                                        char **out_text, size_t *out_len)
{
    if (out_text == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_strbuf buffer;
    milector_strbuf_init(&buffer);
    render(&buffer, input, input_len);

    size_t size = 0;
    char *text = milector_strbuf_detach(&buffer, &size);
    if (text == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }
    *out_text = text;
    if (out_len != NULL)
    {
        *out_len = size;
    }
    return MILECTOR_OK;
}

static milector_error read_all(const char *path, unsigned char **out_data,
                               size_t *out_size)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return MILECTOR_ERR_NOT_FOUND;
    }

    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        return MILECTOR_ERR_IO;
    }
    long size = ftell(file);
    if (size < 0)
    {
        fclose(file);
        return MILECTOR_ERR_IO;
    }
    rewind(file);

    unsigned char *data = malloc((size_t)size + 1);
    if (data == NULL)
    {
        fclose(file);
        return MILECTOR_ERR_MEMORY;
    }
    size_t read = fread(data, 1, (size_t)size, file);
    fclose(file);
    if (read != (size_t)size)
    {
        free(data);
        return MILECTOR_ERR_IO;
    }
    data[size] = '\0';
    *out_data = data;
    *out_size = (size_t)size;
    return MILECTOR_OK;
}

static void extract_title(const char *data, size_t len, char *out,
                          size_t out_size)
{
    out[0] = '\0';
    size_t i = 0;
    while (i < len)
    {
        size_t end = i;
        while (end < len && data[end] != '\n')
        {
            end++;
        }
        size_t line_len = end - i;
        if (line_len > 0 && data[i + line_len - 1] == '\r')
        {
            line_len--;
        }
        size_t heading = 0;
        while (heading < line_len && data[i + heading] == '#')
        {
            heading++;
        }
        if (heading >= 1 && heading <= 6 && heading < line_len &&
                data[i + heading] == ' ')
        {
            size_t start = i + heading + 1;
            while (start < i + line_len && data[start] == ' ')
            {
                start++;
            }
            size_t finish = i + line_len;
            while (finish > start &&
                    (data[finish - 1] == '#' || data[finish - 1] == ' '))
            {
                finish--;
            }
            size_t n = finish - start;
            if (n > 0)
            {
                if (n >= out_size)
                {
                    n = out_size - 1;
                }
                memcpy(out, data + start, n);
                out[n] = '\0';
                return;
            }
        }
        i = end + 1;
    }
}

milector_error milector_markdown_load(const char *path,
                                      milector_reader *reader)
{
    unsigned char *raw = NULL;
    size_t raw_size = 0;
    milector_error err = read_all(path, &raw, &raw_size);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    extract_title((const char *)raw, raw_size, reader->title,
                  sizeof reader->title);

    char *text = NULL;
    size_t text_size = 0;
    err = milector_markdown_render((const char *)raw, raw_size, &text,
                                   &text_size);
    free(raw);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    err = milector_source_adopt_memory(&reader->source,
                                       (unsigned char *)text,
                                       (long long)text_size);
    if (err != MILECTOR_OK)
    {
        free(text);
    }
    return err;
}
