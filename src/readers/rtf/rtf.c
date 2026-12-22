#include "milector/rtf.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/strbuf.h"

static int read_whole(const char *path, unsigned char **out, size_t *out_len)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return 0;
    }
    if (fseek(file, 0, SEEK_END) != 0)
    {
        fclose(file);
        return 0;
    }
    long size = ftell(file);
    if (size < 0)
    {
        fclose(file);
        return 0;
    }
    rewind(file);
    unsigned char *data = malloc((size_t)size + 1);
    if (data == NULL)
    {
        fclose(file);
        return 0;
    }
    size_t read = size > 0 ? fread(data, 1, (size_t)size, file) : 0;
    fclose(file);
    if (read != (size_t)size)
    {
        free(data);
        return 0;
    }
    data[size] = '\0';
    *out = data;
    *out_len = (size_t)size;
    return 1;
}

static void utf8_put(milector_strbuf *out, unsigned int cp)
{
    if (cp > 0x10FFFFu)
    {
        cp = 0xFFFDu;
    }
    if (cp < 0x80)
    {
        milector_strbuf_putc(out, (char)cp);
    }
    else if (cp < 0x800)
    {
        milector_strbuf_putc(out, (char)(0xC0 | (cp >> 6)));
        milector_strbuf_putc(out, (char)(0x80 | (cp & 0x3F)));
    }
    else if (cp < 0x10000)
    {
        milector_strbuf_putc(out, (char)(0xE0 | (cp >> 12)));
        milector_strbuf_putc(out, (char)(0x80 | ((cp >> 6) & 0x3F)));
        milector_strbuf_putc(out, (char)(0x80 | (cp & 0x3F)));
    }
    else
    {
        milector_strbuf_putc(out, (char)(0xF0 | (cp >> 18)));
        milector_strbuf_putc(out, (char)(0x80 | ((cp >> 12) & 0x3F)));
        milector_strbuf_putc(out, (char)(0x80 | ((cp >> 6) & 0x3F)));
        milector_strbuf_putc(out, (char)(0x80 | (cp & 0x3F)));
    }
}

static int word_is(const unsigned char *word, size_t len, const char *value)
{
    size_t vlen = strlen(value);
    return len == vlen && memcmp(word, value, len) == 0;
}

static void newline(milector_strbuf *out)
{
    if (out->len > 0 && out->data[out->len - 1] != '\n')
    {
        milector_strbuf_putc(out, '\n');
    }
}

static int is_skip_destination(const char *word, size_t len)
{
    static const char *const skip[] =
    {
        "fonttbl", "colortbl", "stylesheet", "info", "pict", "header",
        "footer", "footnote", "xmlnstbl", "datastore", "themedata",
        "generator", "listtable", "listoverridetable", "rsidtbl",
        "annotation", "object", "filetbl", "revtbl", "pgptbl"
    };
    for (size_t i = 0; i < sizeof skip / sizeof skip[0]; ++i)
    {
        if (strlen(skip[i]) == len && strncmp(word, skip[i], len) == 0)
        {
            return 1;
        }
    }
    return 0;
}

static void rtf_to_text(const unsigned char *s, size_t n, milector_strbuf *out)
{
    size_t i = 0;
    int depth = 0;
    int skip_depth = 0;
    int uc_skip = 1;
    int pending_uc = 0;

    while (i < n)
    {
        unsigned char c = s[i];

        if (skip_depth > 0)
        {
            if (c == '{')
            {
                depth++;
            }
            else if (c == '}')
            {
                depth--;
                if (depth < skip_depth)
                {
                    skip_depth = 0;
                }
            }
            else if (c == '\\')
            {
                i++;
            }
            i++;
            continue;
        }

        if (pending_uc > 0)
        {
            if (c == '\\' && i + 1 < n && s[i + 1] == '\'')
            {
                i += 4;
            }
            else if (c == '\\')
            {
                i += 2;
            }
            else
            {
                i++;
            }
            pending_uc--;
            continue;
        }

        if (c == '\\')
        {
            i++;
            if (i >= n)
            {
                break;
            }
            unsigned char e = s[i];
            if (e == '\\' || e == '{' || e == '}')
            {
                milector_strbuf_putc(out, (char)e);
                i++;
                continue;
            }
            if (e == '\'')
            {
                i++;
                int value = 0;
                int k = 0;
                while (k < 2 && i < n && isxdigit(s[i]))
                {
                    int d = s[i] <= '9' ? s[i] - '0'
                            : (tolower(s[i]) - 'a' + 10);
                    value = value * 16 + d;
                    i++;
                    k++;
                }
                if (value >= 0x80 && value < 0xA0)
                {
                    /* Rango cp1252: se mapea a Unicode similar. */
                    value = value;
                }
                utf8_put(out, (unsigned int)value);
                continue;
            }
            if (e == 'u')
            {
                i++;
                int negative = 0;
                if (i < n && s[i] == '-')
                {
                    negative = 1;
                    i++;
                }
                long value = 0;
                while (i < n && isdigit(s[i]))
                {
                    value = value * 10 + (s[i] - '0');
                    i++;
                }
                if (negative)
                {
                    value += 65536;
                }
                utf8_put(out, (unsigned int)value);
                if (i < n && s[i] == ' ')
                {
                    i++;
                }
                pending_uc = uc_skip;
                continue;
            }
            if (e == '*')
            {
                i++;
                skip_depth = depth > 0 ? depth : 1;
                continue;
            }
            if (e == '~')
            {
                milector_strbuf_putc(out, ' ');
                i++;
                continue;
            }
            if (e == '_')
            {
                milector_strbuf_putc(out, '-');
                i++;
                continue;
            }
            if (e == '-')
            {
                i++;
                continue;
            }
            if (e == '\r' || e == '\n')
            {
                i++;
                continue;
            }

            size_t start = i;
            while (i < n && isalpha(s[i]))
            {
                i++;
            }
            size_t wl = i - start;
            int has_value = 0;
            long value = 0;
            int negative = 0;
            if (i < n && s[i] == '-')
            {
                negative = 1;
                i++;
            }
            size_t digits = i;
            while (i < n && isdigit(s[i]))
            {
                value = value * 10 + (s[i] - '0');
                i++;
            }
            has_value = i > digits;
            if (has_value && negative)
            {
                value = -value;
            }
            if (i < n && s[i] == ' ')
            {
                i++;
            }

            if (word_is(s + start, wl, "par"))
            {
                newline(out);
            }
            else if (word_is(s + start, wl, "line"))
            {
                newline(out);
            }
            else if (word_is(s + start, wl, "page"))
            {
                newline(out);
            }
            else if (word_is(s + start, wl, "sect"))
            {
                newline(out);
            }
            else if (word_is(s + start, wl, "tab"))
            {
                milector_strbuf_putc(out, ' ');
            }
            else if (word_is(s + start, wl, "uc"))
            {
                if (has_value && value >= 0 && value <= 4)
                {
                    uc_skip = (int)value;
                }
            }
            else if (is_skip_destination((const char *)s + start, wl))
            {
                skip_depth = depth > 0 ? depth : 1;
            }
            continue;
        }

        if (c == '{')
        {
            depth++;
            i++;
            continue;
        }
        if (c == '}')
        {
            if (depth > 0)
            {
                depth--;
            }
            i++;
            continue;
        }
        if (c == '\r' || c == '\n')
        {
            i++;
            continue;
        }
        milector_strbuf_putc(out, (char)c);
        i++;
    }
    newline(out);
}

milector_error milector_rtf_load(const char *path, milector_reader *reader)
{
    if (path == NULL || reader == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    unsigned char *data = NULL;
    size_t len = 0;
    if (!read_whole(path, &data, &len))
    {
        return MILECTOR_ERR_IO;
    }
    if (len < 5 || data[0] != '{' || data[1] != '\\')
    {
        free(data);
        return MILECTOR_ERR_FORMAT;
    }

    milector_strbuf text;
    milector_strbuf_init(&text);
    rtf_to_text(data, len, &text);
    free(data);

    size_t text_size = 0;
    char *content = milector_strbuf_detach(&text, &text_size);
    if (content == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }
    milector_error err = milector_source_adopt_memory(
                             &reader->source, (unsigned char *)content, (long long)text_size);
    if (err != MILECTOR_OK)
    {
        free(content);
    }
    return err;
}
