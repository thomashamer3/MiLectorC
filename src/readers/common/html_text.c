/*
 * Extractor comun de texto a partir de HTML/XHTML/XML. Se comparte entre los
 * lectores de formatos que envuelven marcado (HTML, EPUB, DOCX, ODT, FB2).
 * Es deliberadamente tolerante: no valida el documento, solo reconoce etiquetas,
 * entidades y bloques suficientes para reconstruir un texto legible.
 */
#include "milector/html_text.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

static int ci_starts(const char *s, const char *prefix)
{
    while (*prefix != '\0')
    {
        if (*s == '\0' ||
                tolower((unsigned char)*s) != tolower((unsigned char)*prefix))
        {
            return 0;
        }
        s++;
        prefix++;
    }
    return 1;
}

static int ci_equals(const char *a, const char *b)
{
    while (*a != '\0' && *b != '\0')
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
        {
            return 0;
        }
        a++;
        b++;
    }
    return *a == '\0' && *b == '\0';
}

static int is_block_tag(const char *tag)
{
    static const char *const blocks[] =
    {
        /* HTML */
        "p", "div", "br", "li", "ul", "ol", "h1", "h2", "h3", "h4",
        "h5", "h6", "tr", "td", "th", "table", "section", "article",
        "header", "footer", "blockquote", "pre", "hr", "figcaption",
        "figure", "body", "dl", "dt", "dd",
        /* DOCX (WordprocessingML) */
        "w:p", "w:br", "w:cr", "w:tbl", "w:tr", "w:tc",
        /* ODT (OpenDocument) */
        "text:p", "text:h", "text:line-break", "text:tab", "table:table",
        "table:table-row", "table:table-cell",
        /* FB2 */
        "section", "title", "subtitle", "cite", "epigraph", "poem",
        "stanza", "v", "empty-line"
    };
    for (size_t i = 0; i < sizeof blocks / sizeof blocks[0]; ++i)
    {
        if (ci_equals(tag, blocks[i]))
        {
            return 1;
        }
    }
    return 0;
}

static int is_tag_char(int c)
{
    return isalnum((unsigned char)c) || c == ':' || c == '-' || c == '_' ||
           c == '!' || c == '.';
}

size_t milector_html_decode_entity(const char *s, size_t len, size_t *consumed,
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

    if (s[1] == '#')
    {
        int hex = (end > 2 && (s[2] == 'x' || s[2] == 'X'));
        size_t start = hex ? 3 : 2;
        unsigned int value = 0;
        int any = 0;
        for (size_t i = start; i < end; ++i)
        {
            int digit;
            int c = s[i];
            if (hex)
            {
                if (c >= '0' && c <= '9') digit = c - '0';
                else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
                else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
                else return 0;
            }
            else
            {
                if (!isdigit((unsigned char)c)) return 0;
                digit = c - '0';
            }
            value = value * (hex ? 16u : 10u) + (unsigned int)digit;
            any = 1;
        }
        if (!any || out_cap < 4)
        {
            return 0;
        }
        unsigned int cp = value;
        size_t written = 0;
        if (cp < 0x80)
        {
            out[0] = (char)cp;
            written = 1;
        }
        else if (cp < 0x800)
        {
            out[0] = (char)(0xC0 | (cp >> 6));
            out[1] = (char)(0x80 | (cp & 0x3F));
            written = 2;
        }
        else if (cp < 0x10000)
        {
            out[0] = (char)(0xE0 | (cp >> 12));
            out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[2] = (char)(0x80 | (cp & 0x3F));
            written = 3;
        }
        else
        {
            out[0] = (char)(0xF0 | (cp >> 18));
            out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[3] = (char)(0x80 | (cp & 0x3F));
            written = 4;
        }
        *consumed = end + 1;
        return written;
    }

    struct
    {
        const char *name;
        const char *value;
    } table[] =
    {
        { "amp", "&" },   { "lt", "<" },    { "gt", ">" },
        { "quot", "\"" }, { "apos", "'" },  { "nbsp", " " },
        { "ndash", "\xE2\x80\x93" }, { "mdash", "\xE2\x80\x94" },
        { "hellip", "\xE2\x80\xA6" }, { "laquo", "\xC2\xAB" },
        { "raquo", "\xC2\xBB" }, { "deg", "\xC2\xB0" },
        { "aacute", "\xC3\xA1" }, { "eacute", "\xC3\xA9" },
        { "iacute", "\xC3\xAD" }, { "oacute", "\xC3\xB3" },
        { "uacute", "\xC3\xBA" }, { "ntilde", "\xC3\xB1" },
        { "Aacute", "\xC3\x81" }, { "Eacute", "\xC3\x89" },
        { "Iacute", "\xC3\x8D" }, { "Oacute", "\xC3\x93" },
        { "Uacute", "\xC3\x9A" }, { "Ntilde", "\xC3\x91" },
    };
    for (size_t i = 0; i < sizeof table / sizeof table[0]; ++i)
    {
        size_t nlen = strlen(table[i].name);
        if (nlen == end - 1 && strncmp(s + 1, table[i].name, nlen) == 0)
        {
            size_t vlen = strlen(table[i].value);
            if (vlen > out_cap)
            {
                return 0;
            }
            memcpy(out, table[i].value, vlen);
            *consumed = end + 1;
            return vlen;
        }
    }
    return 0;
}

void milector_html_to_text(const char *data, size_t len, milector_strbuf *out)
{
    size_t i = 0;
    int pending_newline = 0;
    int skip_content = 0;
    char tag[64];

    while (i < len)
    {
        char c = data[i];

        if (skip_content)
        {
            if (c == '<' &&
                    (ci_starts(data + i, "</script") ||
                     ci_starts(data + i, "</style") || ci_starts(data + i, "</head")))
            {
                skip_content = 0;
                while (i < len && data[i] != '>')
                {
                    i++;
                }
                if (i < len)
                {
                    i++;
                }
            }
            else
            {
                i++;
            }
            continue;
        }

        if (c == '<')
        {
            if (strncmp(data + i, "<!--", 4) == 0)
            {
                const char *end = strstr(data + i + 4, "-->");
                i = end != NULL ? (size_t)(end - data) + 3 : len;
                continue;
            }
            size_t j = i + 1;
            int closing = 0;
            if (j < len && data[j] == '/')
            {
                closing = 1;
                j++;
            }
            size_t tag_len = 0;
            while (j < len && tag_len < sizeof tag - 1 && is_tag_char(data[j]))
            {
                tag[tag_len++] = data[j++];
            }
            tag[tag_len] = '\0';

            if (!closing && (ci_equals(tag, "script") || ci_equals(tag, "style") ||
                             ci_equals(tag, "head")))
            {
                skip_content = 1;
            }
            if (closing || tag_len > 0)
            {
                if (is_block_tag(tag))
                {
                    pending_newline = 1;
                }
            }
            while (i < len && data[i] != '>')
            {
                i++;
            }
            if (i < len)
            {
                i++;
            }
            continue;
        }

        if (c == '&')
        {
            char decoded[8];
            size_t consumed = 0;
            size_t written = milector_html_decode_entity(data + i, len - i,
                             &consumed, decoded,
                             sizeof decoded);
            if (written > 0)
            {
                milector_strbuf_put(out, decoded, written);
                i += consumed;
                continue;
            }
        }

        if (pending_newline &&
                (c == ' ' || c == '\t' || c == '\n' || c == '\r'))
        {
            i++;
            continue;
        }

        if (pending_newline)
        {
            if (out->len == 0 || out->data[out->len - 1] != '\n')
            {
                milector_strbuf_putc(out, '\n');
            }
            pending_newline = 0;
        }

        if (c == '\r')
        {
            i++;
            continue;
        }
        if (c == '\n' || c == '\t')
        {
            c = ' ';
        }
        if (c == ' ' && out->len > 0 && out->data[out->len - 1] == ' ')
        {
            i++;
            continue;
        }
        milector_strbuf_putc(out, c);
        i++;
    }

    if (pending_newline)
    {
        if (out->len == 0 || out->data[out->len - 1] != '\n')
        {
            milector_strbuf_putc(out, '\n');
        }
    }
}

int milector_xml_tag_text(const char *xml, size_t len, const char *tag,
                          char *out, size_t out_size)
{
    if (xml == NULL || tag == NULL || out == NULL || out_size == 0)
    {
        return 0;
    }
    char open[96];
    char close[96];
    snprintf(open, sizeof open, "<%s", tag);
    snprintf(close, sizeof close, "</%s", tag);

    size_t olen = strlen(open);
    const char *p = NULL;
    for (size_t i = 0; i + olen <= len; ++i)
    {
        if (xml[i] == '<' && strncmp(xml + i, open, olen) == 0)
        {
            p = xml + i;
            break;
        }
    }
    if (p == NULL)
    {
        return 0;
    }
    const char *gt = memchr(p, '>', (size_t)(xml + len - p));
    if (gt == NULL)
    {
        return 0;
    }
    const char *start = gt + 1;
    const char *end = NULL;
    for (const char *q = start; q + strlen(close) <= xml + len; ++q)
    {
        if (*q == '<' && strncmp(q, close, strlen(close)) == 0)
        {
            end = q;
            break;
        }
    }
    if (end == NULL || end < start)
    {
        return 0;
    }

    milector_strbuf raw;
    milector_strbuf_init(&raw);
    milector_html_to_text(start, (size_t)(end - start), &raw);

    size_t begin = 0;
    while (begin < raw.len &&
            isspace((unsigned char)raw.data[begin]))
    {
        begin++;
    }
    size_t finish = raw.len;
    while (finish > begin && isspace((unsigned char)raw.data[finish - 1]))
    {
        finish--;
    }
    size_t n = finish - begin;
    if (n == 0)
    {
        milector_strbuf_free(&raw);
        return 0;
    }
    if (n >= out_size)
    {
        n = out_size - 1;
    }
    if (raw.data != NULL)
    {
        memcpy(out, raw.data + begin, n);
    }
    out[n] = '\0';
    milector_strbuf_free(&raw);
    return 1;
}

