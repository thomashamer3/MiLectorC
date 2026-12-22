/*
 * Lector de PDF autonomo. No depende de bibliotecas externas: interpreta la
 * estructura de objetos indirectos, el arbol de paginas, los flujos de
 * contenido (FlateDecode) y los operadores de texto mas habituales.
 *
 * El objetivo es la lectura de texto, no el renderizado: se extrae el texto
 * de cada pagina, se registra como capitulo y se conserva el orden del
 * documento. Las limitaciones se documentan en docs/formats.md.
 */
#include "milector/pdf.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/inflate.h"
#include "milector/strbuf.h"

#define PDF_MAX_OBJECTS 200000
#define PDF_MAX_PAGES 50000
#define PDF_STREAM_MIN (64u * 1024u)
#define PDF_STREAM_MAX (64u * 1024u * 1024u)

typedef struct
{
    long long num;
    const unsigned char *data;
    size_t len;
    int from_objstm;
} pdf_object;

typedef struct
{
    pdf_object *items;
    size_t count;
    size_t cap;
    unsigned char **owned;
    size_t owned_count;
    size_t owned_cap;
} pdf_doc;

typedef struct
{
    long long *items;
    size_t count;
    size_t cap;
} pdf_list;

/* ------------------------------ utilidades ------------------------------ */

static int is_ws(unsigned char c)
{
    return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\f' ||
           c == '\0';
}

static int is_delim(unsigned char c)
{
    return is_ws(c) || c == '(' || c == ')' || c == '<' || c == '>' ||
           c == '[' || c == ']' || c == '{' || c == '}' || c == '/' || c == '%';
}

static const unsigned char *mem_find(const unsigned char *hay, size_t hlen,
                                     const char *needle, size_t offset)
{
    size_t nlen = strlen(needle);
    if (nlen == 0 || offset >= hlen || hlen - offset < nlen)
    {
        return NULL;
    }
    for (size_t i = offset; i + nlen <= hlen; ++i)
    {
        if (hay[i] == (unsigned char)needle[0] &&
                memcmp(hay + i, needle, nlen) == 0)
        {
            return hay + i;
        }
    }
    return NULL;
}

static void skip_ws(const unsigned char *s, size_t len, size_t *i)
{
    while (*i < len && is_ws(s[*i]))
    {
        (*i)++;
    }
}

static int list_push(pdf_list *list, long long value)
{
    if (list->count == list->cap)
    {
        size_t next = list->cap == 0 ? 32 : list->cap * 2;
        long long *grown = realloc(list->items, next * sizeof *grown);
        if (grown == NULL)
        {
            return -1;
        }
        list->items = grown;
        list->cap = next;
    }
    list->items[list->count++] = value;
    return 0;
}

static int list_contains(const pdf_list *list, long long value)
{
    for (size_t i = 0; i < list->count; ++i)
    {
        if (list->items[i] == value)
        {
            return 1;
        }
    }
    return 0;
}

static int doc_own(pdf_doc *doc, unsigned char *buffer)
{
    if (doc->owned_count == doc->owned_cap)
    {
        size_t next = doc->owned_cap == 0 ? 16 : doc->owned_cap * 2;
        unsigned char **grown = realloc(doc->owned, next * sizeof *grown);
        if (grown == NULL)
        {
            return -1;
        }
        doc->owned = grown;
        doc->owned_cap = next;
    }
    doc->owned[doc->owned_count++] = buffer;
    return 0;
}

/* ------------------------------ objetos --------------------------------- */

static int parse_obj_header(const unsigned char *s, size_t len, size_t p,
                            long long *out_num, size_t *out_body)
{
    if (p + 3 > len || memcmp(s + p, "obj", 3) != 0)
    {
        return 0;
    }
    if (p + 3 < len && !is_delim(s[p + 3]))
    {
        return 0;
    }
    if (p < 1 || !is_ws(s[p - 1]))
    {
        return 0;
    }

    size_t q = p;
    while (q > 0 && is_ws(s[q - 1]))
    {
        q--;
    }
    size_t gen_hi = q;
    size_t gen_lo = gen_hi;
    while (gen_lo > 0 && isdigit(s[gen_lo - 1]))
    {
        gen_lo--;
    }
    if (gen_lo == gen_hi)
    {
        return 0;
    }

    size_t obj_hi = gen_lo;
    while (obj_hi > 0 && is_ws(s[obj_hi - 1]))
    {
        obj_hi--;
    }
    size_t obj_lo = obj_hi;
    while (obj_lo > 0 && isdigit(s[obj_lo - 1]))
    {
        obj_lo--;
    }
    if (obj_lo == obj_hi)
    {
        return 0;
    }
    if (obj_lo > 0 && !is_ws(s[obj_lo - 1]))
    {
        return 0;
    }

    long long num = 0;
    for (size_t i = obj_lo; i < obj_hi; ++i)
    {
        num = num * 10 + (s[i] - '0');
    }
    *out_num = num;
    *out_body = p + 3;
    return 1;
}

static void collect_objects(pdf_doc *doc, const unsigned char *data,
                            size_t len)
{
    size_t i = 0;
    while (i + 3 <= len && doc->count < PDF_MAX_OBJECTS)
    {
        const unsigned char *p = mem_find(data + i, len - i, "obj", 0);
        if (p == NULL)
        {
            break;
        }
        size_t pos = (size_t)(p - data);
        long long num = 0;
        size_t body = 0;
        if (parse_obj_header(data, len, pos, &num, &body))
        {
            const unsigned char *ep = mem_find(data + body, len - body,
                                               "endobj", 0);
            size_t end = ep != NULL ? (size_t)(ep - data) : len;
            if (doc->count == doc->cap)
            {
                size_t next = doc->cap == 0 ? 256 : doc->cap * 2;
                if (next > PDF_MAX_OBJECTS)
                {
                    next = PDF_MAX_OBJECTS;
                }
                pdf_object *grown = realloc(doc->items,
                                            next * sizeof *grown);
                if (grown == NULL)
                {
                    return;
                }
                doc->items = grown;
                doc->cap = next;
            }
            while (body < end && is_ws(data[body]))
            {
                body++;
            }
            doc->items[doc->count].num = num;
            doc->items[doc->count].data = data + body;
            doc->items[doc->count].len = end > body ? end - body : 0;
            doc->items[doc->count].from_objstm = 0;
            doc->count++;
        }
        i = pos + 3;
    }
}

static int compare_objects(const void *a, const void *b)
{
    const pdf_object *oa = a;
    const pdf_object *ob = b;
    if (oa->num < ob->num)
    {
        return -1;
    }
    if (oa->num > ob->num)
    {
        return 1;
    }
    return 0;
}

static const pdf_object *find_object(const pdf_doc *doc, long long num)
{
    size_t lo = 0;
    size_t hi = doc->count;
    while (lo < hi)
    {
        size_t mid = lo + (hi - lo) / 2;
        if (doc->items[mid].num < num)
        {
            lo = mid + 1;
        }
        else
        {
            hi = mid;
        }
    }
    if (lo < doc->count && doc->items[lo].num == num)
    {
        return &doc->items[lo];
    }
    return NULL;
}

/* ----------------------------- diccionarios ----------------------------- */

static int find_dict(const unsigned char *s, size_t len, const unsigned char **out,
                     size_t *out_len)
{
    size_t i = 0;
    while (i + 1 < len)
    {
        if (s[i] == '<' && s[i + 1] == '<')
        {
            int depth = 0;
            size_t j = i;
            while (j + 1 < len)
            {
                if (s[j] == '%')
                {
                    while (j < len && s[j] != '\n')
                    {
                        j++;
                    }
                    continue;
                }
                if (s[j] == '(')
                {
                    int nest = 1;
                    j++;
                    while (j < len && nest > 0)
                    {
                        if (s[j] == '\\')
                        {
                            j += 2;
                            continue;
                        }
                        if (s[j] == '(')
                        {
                            nest++;
                        }
                        else if (s[j] == ')')
                        {
                            nest--;
                        }
                        j++;
                    }
                    continue;
                }
                if (s[j] == '<' && s[j + 1] == '<')
                {
                    depth++;
                    j += 2;
                    continue;
                }
                if (s[j] == '>' && s[j + 1] == '>')
                {
                    depth--;
                    j += 2;
                    if (depth == 0)
                    {
                        *out = s + i;
                        *out_len = j - i;
                        return 1;
                    }
                    continue;
                }
                j++;
            }
            return 0;
        }
        i++;
    }
    return 0;
}

static int name_char(unsigned char c)
{
    return !is_delim(c);
}

static const unsigned char *dict_find(const unsigned char *d, size_t dlen,
                                      const char *key)
{
    size_t klen = strlen(key);
    for (size_t i = 0; i + klen + 1 < dlen; ++i)
    {
        if (d[i] != '/')
        {
            continue;
        }
        if (memcmp(d + i + 1, key, klen) != 0)
        {
            continue;
        }
        size_t after = i + 1 + klen;
        if (after < dlen && name_char(d[after]))
        {
            continue;
        }
        return d + after;
    }
    return NULL;
}

static int read_name(const unsigned char *p, size_t len, size_t *i, char *out,
                     size_t out_size)
{
    *i = 0;
    while (*i < len && is_ws(p[*i]))
    {
        (*i)++;
    }
    if (*i >= len || p[*i] != '/')
    {
        return 0;
    }
    (*i)++;
    size_t n = 0;
    while (*i < len && name_char(p[*i]))
    {
        if (n + 1 < out_size)
        {
            out[n++] = (char)p[*i];
        }
        (*i)++;
    }
    out[n] = '\0';
    return 1;
}

static int dict_type_is(const unsigned char *d, size_t dlen, const char *type)
{
    const unsigned char *v = dict_find(d, dlen, "Type");
    if (v == NULL)
    {
        return 0;
    }
    size_t i = 0;
    char name[64];
    if (!read_name(v, dlen - (size_t)(v - d), &i, name, sizeof name))
    {
        return 0;
    }
    return strcmp(name, type) == 0;
}

/* ------------------------------- numeros -------------------------------- */

static int parse_int(const unsigned char *p, size_t len, size_t *i,
                     long long *out)
{
    while (*i < len && is_ws(p[*i]))
    {
        (*i)++;
    }
    int negative = 0;
    if (*i < len && (p[*i] == '-' || p[*i] == '+'))
    {
        negative = p[*i] == '-';
        (*i)++;
    }
    size_t start = *i;
    long long value = 0;
    while (*i < len && isdigit(p[*i]))
    {
        value = value * 10 + (p[*i] - '0');
        (*i)++;
    }
    if (*i == start)
    {
        return 0;
    }
    *out = negative ? -value : value;
    return 1;
}

/* Interpreta "N M R" como referencia a un objeto. */
static int parse_ref(const unsigned char *p, size_t len, long long *out_num)
{
    size_t i = 0;
    long long num = 0;
    long long gen = 0;
    if (!parse_int(p, len, &i, &num))
    {
        return 0;
    }
    while (i < len && is_ws(p[i]))
    {
        i++;
    }
    size_t before_gen = i;
    if (!parse_int(p, len, &i, &gen))
    {
        return 0;
    }
    if (before_gen == i)
    {
        return 0;
    }
    while (i < len && is_ws(p[i]))
    {
        i++;
    }
    if (i < len && p[i] == 'R')
    {
        *out_num = num;
        return 1;
    }
    return 0;
}

/* ------------------------------- flujos --------------------------------- */

static int strip_zlib(const unsigned char **in, size_t *len)
{
    const unsigned char *p = *in;
    size_t n = *len;
    if (n >= 2 && (p[0] & 0x0F) == 8 && ((p[0] << 8 | p[1]) % 31) == 0)
    {
        *in = p + 2;
        *len = n - 2;
    }
    return 1;
}

static int inflate_alloc(const unsigned char *in, size_t len,
                         unsigned char **out, size_t *out_len)
{
    strip_zlib(&in, &len);
    size_t cap = PDF_STREAM_MIN;
    while (cap <= PDF_STREAM_MAX)
    {
        unsigned char *buffer = malloc(cap);
        if (buffer == NULL)
        {
            return 0;
        }
        size_t written = 0;
        milector_error err = milector_inflate(in, len, buffer, cap, &written);
        if (err == MILECTOR_OK)
        {
            *out = buffer;
            *out_len = written;
            return 1;
        }
        free(buffer);
        cap *= 2;
    }
    return 0;
}

/*
 * Decodifica el flujo del objeto apuntado por el cuerpo s..s+n. Devuelve 1 y
 * deja en out/out_len los bytes del flujo; si el flujo estaba comprimido,
 * *allocated indica que el llamador debe liberar el buffer.
 */
static int decode_stream(pdf_doc *doc, const unsigned char *s, size_t n,
                         const unsigned char **out, size_t *out_len,
                         int *allocated)
{
    const unsigned char *d = NULL;
    size_t dlen = 0;
    if (!find_dict(s, n, &d, &dlen))
    {
        return 0;
    }

    const unsigned char *sp = mem_find(s, n, "stream", (size_t)(d - s) + dlen);
    if (sp == NULL)
    {
        return 0;
    }
    size_t pos = (size_t)(sp - s) + 6;
    if (pos < n && s[pos] == '\r')
    {
        pos++;
    }
    if (pos < n && s[pos] == '\n')
    {
        pos++;
    }

    size_t data_start = pos;
    size_t data_end = n;

    const unsigned char *lenp = dict_find(d, dlen, "Length");
    long long declared = -1;
    if (lenp != NULL)
    {
        long long ref = 0;
        if (parse_ref(lenp, (size_t)(d + dlen - lenp), &ref))
        {
            const pdf_object *lo = find_object(doc, ref);
            if (lo != NULL)
            {
                size_t li = 0;
                parse_int(lo->data, lo->len, &li, &declared);
            }
        }
        else
        {
            size_t li = 0;
            parse_int(lenp, (size_t)(d + dlen - lenp), &li, &declared);
        }
    }

    const unsigned char *esp = mem_find(s + data_start, n - data_start,
                                        "endstream", 0);
    size_t hard_end = esp != NULL ? (size_t)(esp - s) : n;
    while (hard_end > data_start && is_ws(s[hard_end - 1]))
    {
        hard_end--;
    }

    if (declared >= 0 && data_start + (size_t)declared <= hard_end)
    {
        data_end = data_start + (size_t)declared;
    }
    else
    {
        data_end = hard_end;
    }
    if (data_end < data_start)
    {
        data_end = data_start;
    }

    int flate = 0;
    const unsigned char *fp = dict_find(d, dlen, "Filter");
    if (fp != NULL)
    {
        /* Solo se admite FlateDecode (con o sin array). */
        const unsigned char *fpos = fp;
        size_t flen = (size_t)(d + dlen - fp);
        const unsigned char *fl = mem_find(fpos, flen, "FlateDecode", 0);
        const unsigned char *other = mem_find(fpos, flen, "Decode", 0);
        if (fl != NULL)
        {
            flate = 1;
        }
        else if (other != NULL)
        {
            return 0;
        }
    }

    if (!flate)
    {
        *out = s + data_start;
        *out_len = data_end - data_start;
        *allocated = 0;
        return 1;
    }

    unsigned char *buffer = NULL;
    size_t written = 0;
    if (!inflate_alloc(s + data_start, data_end - data_start, &buffer, &written))
    {
        return 0;
    }
    *out = buffer;
    *out_len = written;
    *allocated = 1;
    return 1;
}

/* --------------------------- extraccion de texto ------------------------ */

static void pending_flush(milector_strbuf *pending, milector_strbuf *out)
{
    if (pending->len > 0)
    {
        milector_strbuf_put(out, pending->data, pending->len);
        pending->len = 0;
        if (pending->data != NULL)
        {
            pending->data[0] = '\0';
        }
    }
}

static void text_newline(milector_strbuf *out)
{
    if (out->len > 0 && out->data[out->len - 1] != '\n')
    {
        milector_strbuf_putc(out, '\n');
    }
}

static size_t parse_literal_string(const unsigned char *s, size_t n, size_t i,
                                   milector_strbuf *pending)
{
    i++;
    int depth = 0;
    while (i < n)
    {
        unsigned char c = s[i];
        if (c == '\\')
        {
            i++;
            if (i >= n)
            {
                break;
            }
            unsigned char e = s[i];
            if (e == 'n')
            {
                milector_strbuf_putc(pending, '\n');
                i++;
            }
            else if (e == 'r')
            {
                milector_strbuf_putc(pending, '\r');
                i++;
            }
            else if (e == 't')
            {
                milector_strbuf_putc(pending, '\t');
                i++;
            }
            else if (e == 'b')
            {
                milector_strbuf_putc(pending, '\b');
                i++;
            }
            else if (e == 'f')
            {
                milector_strbuf_putc(pending, '\f');
                i++;
            }
            else if (e == '\r')
            {
                i++;
                if (i < n && s[i] == '\n')
                {
                    i++;
                }
            }
            else if (e == '\n')
            {
                i++;
            }
            else if (e >= '0' && e <= '7')
            {
                int value = 0;
                int k = 0;
                while (k < 3 && i < n && s[i] >= '0' && s[i] <= '7')
                {
                    value = value * 8 + (s[i] - '0');
                    i++;
                    k++;
                }
                milector_strbuf_putc(pending, (char)value);
            }
            else
            {
                milector_strbuf_putc(pending, (char)e);
                i++;
            }
            continue;
        }
        if (c == '(')
        {
            depth++;
            milector_strbuf_putc(pending, '(');
            i++;
            continue;
        }
        if (c == ')')
        {
            if (depth == 0)
            {
                i++;
                break;
            }
            depth--;
            milector_strbuf_putc(pending, ')');
            i++;
            continue;
        }
        milector_strbuf_putc(pending, (char)c);
        i++;
    }
    return i;
}

static int hex_value(unsigned char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static size_t parse_hex_string(const unsigned char *s, size_t n, size_t i,
                               milector_strbuf *pending)
{
    i++;
    int hi = -1;
    while (i < n && s[i] != '>')
    {
        int d = hex_value(s[i]);
        if (d >= 0)
        {
            if (hi < 0)
            {
                hi = d;
            }
            else
            {
                milector_strbuf_putc(pending, (char)(hi * 16 + d));
                hi = -1;
            }
        }
        i++;
    }
    if (i < n)
    {
        i++;
    }
    return i;
}

static int op_is(const unsigned char *op, size_t len, const char *value)
{
    size_t vlen = strlen(value);
    return len == vlen && memcmp(op, value, len) == 0;
}

static void extract_content(const unsigned char *s, size_t n,
                            milector_strbuf *out)
{
    milector_strbuf pending;
    milector_strbuf_init(&pending);

    size_t i = 0;
    int array_depth = 0;

    while (i < n)
    {
        unsigned char c = s[i];

        if (is_ws(c))
        {
            i++;
            continue;
        }
        if (c == '%')
        {
            while (i < n && s[i] != '\n')
            {
                i++;
            }
            continue;
        }
        if (c == '(')
        {
            i = parse_literal_string(s, n, i, &pending);
            continue;
        }
        if (c == '<' && i + 1 < n && s[i + 1] == '<')
        {
            i += 2;
            continue;
        }
        if (c == '<')
        {
            i = parse_hex_string(s, n, i, &pending);
            continue;
        }
        if (c == '>')
        {
            i++;
            continue;
        }
        if (c == '[')
        {
            array_depth++;
            i++;
            continue;
        }
        if (c == ']')
        {
            if (array_depth > 0)
            {
                array_depth--;
            }
            i++;
            continue;
        }
        if (c == '/')
        {
            i++;
            while (i < n && !is_delim(s[i]))
            {
                i++;
            }
            continue;
        }
        if (c == '\'')
        {
            pending_flush(&pending, out);
            i++;
            continue;
        }
        if (c == '"')
        {
            pending_flush(&pending, out);
            i++;
            continue;
        }
        if (isdigit(c) || c == '-' || c == '+' || c == '.')
        {
            double value = 0;
            int negative = 0;
            if (c == '-' || c == '+')
            {
                negative = c == '-';
                i++;
            }
            while (i < n && (isdigit(s[i]) || s[i] == '.'))
            {
                if (s[i] != '.')
                {
                    value = value * 10 + (s[i] - '0');
                }
                i++;
            }
            if (negative)
            {
                value = -value;
            }
            if (array_depth > 0 && value <= -120)
            {
                milector_strbuf_putc(&pending, ' ');
            }
            continue;
        }
        if (isalpha(c))
        {
            size_t start = i;
            while (i < n && isalpha(s[i]))
            {
                i++;
            }
            const unsigned char *op = s + start;
            size_t oplen = i - start;

            if (op_is(op, oplen, "Tj") || op_is(op, oplen, "TJ"))
            {
                pending_flush(&pending, out);
            }
            else if (op_is(op, oplen, "Td") || op_is(op, oplen, "TD") ||
                     op_is(op, oplen, "T*") || op_is(op, oplen, "ET") ||
                     op_is(op, oplen, "BT"))
            {
                pending_flush(&pending, out);
                text_newline(out);
            }
            else if (op_is(op, oplen, "ID"))
            {
                const unsigned char *ei = mem_find(s, n, "EI", i);
                i = ei != NULL ? (size_t)(ei - s) + 2 : n;
            }
            else
            {
                pending.len = 0;
                if (pending.data != NULL)
                {
                    pending.data[0] = '\0';
                }
            }
            continue;
        }
        i++;
    }

    pending_flush(&pending, out);
    text_newline(out);
    milector_strbuf_free(&pending);
}

/* ------------------------- cadenas de metadatos ------------------------- */

static size_t utf16be_to_utf8(const unsigned char *s, size_t n, char *out,
                              size_t cap)
{
    size_t o = 0;
    for (size_t i = 0; i + 1 < n; i += 2)
    {
        unsigned int cp = ((unsigned int)s[i] << 8) | s[i + 1];
        if (cp >= 0xD800 && cp <= 0xDBFF && i + 3 < n)
        {
            unsigned int lo = ((unsigned int)s[i + 2] << 8) | s[i + 3];
            if (lo >= 0xDC00 && lo <= 0xDFFF)
            {
                cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                i += 2;
            }
        }
        if (o + 4 >= cap)
        {
            break;
        }
        if (cp < 0x80)
        {
            out[o++] = (char)cp;
        }
        else if (cp < 0x800)
        {
            out[o++] = (char)(0xC0 | (cp >> 6));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        }
        else if (cp < 0x10000)
        {
            out[o++] = (char)(0xE0 | (cp >> 12));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        }
        else
        {
            out[o++] = (char)(0xF0 | (cp >> 18));
            out[o++] = (char)(0x80 | ((cp >> 12) & 0x3F));
            out[o++] = (char)(0x80 | ((cp >> 6) & 0x3F));
            out[o++] = (char)(0x80 | (cp & 0x3F));
        }
    }
    out[o] = '\0';
    return o;
}

static int decode_string_value(const unsigned char *p, size_t len, char *out,
                               size_t cap)
{
    size_t i = 0;
    skip_ws(p, len, &i);
    if (i >= len)
    {
        return 0;
    }
    if (p[i] == '(')
    {
        milector_strbuf buf;
        milector_strbuf_init(&buf);
        parse_literal_string(p, len, i, &buf);
        size_t n = buf.len < cap - 1 ? buf.len : cap - 1;
        if (buf.data != NULL)
        {
            memcpy(out, buf.data, n);
        }
        out[n] = '\0';
        milector_strbuf_free(&buf);
        return 1;
    }
    if (p[i] == '<' && !(i + 1 < len && p[i + 1] == '<'))
    {
        milector_strbuf buf;
        milector_strbuf_init(&buf);
        parse_hex_string(p, len, i, &buf);
        unsigned char *raw = (unsigned char *)buf.data;
        size_t rawlen = buf.len;
        if (rawlen >= 2 && raw[0] == 0xFE && raw[1] == 0xFF)
        {
            utf16be_to_utf8(raw + 2, rawlen - 2, out, cap);
        }
        else
        {
            size_t n = rawlen < cap - 1 ? rawlen : cap - 1;
            if (raw != NULL)
            {
                memcpy(out, raw, n);
            }
            out[n] = '\0';
        }
        milector_strbuf_free(&buf);
        return 1;
    }
    return 0;
}

/* ------------------------------- ObjStm --------------------------------- */

static long long dict_int(const unsigned char *d, size_t dlen, const char *key,
                          long long fallback)
{
    const unsigned char *v = dict_find(d, dlen, key);
    if (v == NULL)
    {
        return fallback;
    }
    size_t i = 0;
    long long value = 0;
    if (!parse_int(v, (size_t)(d + dlen - v), &i, &value))
    {
        return fallback;
    }
    return value;
}

static void expand_object_stream(pdf_doc *doc, const pdf_object *obj)
{
    const unsigned char *data = NULL;
    size_t len = 0;
    int allocated = 0;
    if (!decode_stream(doc, obj->data, obj->len, &data, &len, &allocated))
    {
        return;
    }
    if (!allocated)
    {
        return;
    }
    if (doc_own(doc, (unsigned char *)data) != 0)
    {
        free((void *)data);
        return;
    }

    const unsigned char *d = NULL;
    size_t dlen = 0;
    if (!find_dict(data, len, &d, &dlen))
    {
        return;
    }
    long long count = dict_int(d, dlen, "N", -1);
    long long first = dict_int(d, dlen, "First", -1);
    if (count <= 0 || first < 0 || (size_t)first > len)
    {
        return;
    }

    /* Cabecera: N pares "num offset". */
    size_t i = 0;
    for (long long k = 0; k < count && i < (size_t)first; ++k)
    {
        long long num = 0;
        long long off = 0;
        if (!parse_int(data, (size_t)first, &i, &num))
        {
            break;
        }
        if (!parse_int(data, (size_t)first, &i, &off))
        {
            break;
        }
        size_t base = (size_t)first + (size_t)off;
        if (base >= len)
        {
            continue;
        }
        size_t end = len;
        if (k + 1 < count)
        {
            /* El limite se refina con el offset siguiente; se recalcula aparte. */
        }
        if (doc->count == doc->cap && doc->cap < PDF_MAX_OBJECTS)
        {
            size_t next = doc->cap == 0 ? 256 : doc->cap * 2;
            if (next > PDF_MAX_OBJECTS)
            {
                next = PDF_MAX_OBJECTS;
            }
            pdf_object *grown = realloc(doc->items, next * sizeof *grown);
            if (grown == NULL)
            {
                return;
            }
            doc->items = grown;
            doc->cap = next;
        }
        if (doc->count >= PDF_MAX_OBJECTS)
        {
            return;
        }
        doc->items[doc->count].num = num;
        doc->items[doc->count].data = data + base;
        doc->items[doc->count].len = end - base;
        doc->items[doc->count].from_objstm = 1;
        doc->count++;
    }
}

/* ----------------------------- paginas ---------------------------------- */

static void collect_pages(pdf_doc *doc, long long node, pdf_list *pages,
                          pdf_list *visited, int depth)
{
    if (depth > 64 || list_contains(visited, node))
    {
        return;
    }
    if (list_push(visited, node) != 0)
    {
        return;
    }
    const pdf_object *obj = find_object(doc, node);
    if (obj == NULL)
    {
        return;
    }
    const unsigned char *d = NULL;
    size_t dlen = 0;
    if (!find_dict(obj->data, obj->len, &d, &dlen))
    {
        return;
    }
    if (dict_type_is(d, dlen, "Page"))
    {
        list_push(pages, node);
        return;
    }

    const unsigned char *kids = dict_find(d, dlen, "Kids");
    if (kids == NULL)
    {
        return;
    }
    size_t remaining = (size_t)(d + dlen - kids);
    size_t i = 0;
    skip_ws(kids, remaining, &i);
    if (i >= remaining || kids[i] != '[')
    {
        return;
    }
    i++;
    while (i < remaining && kids[i] != ']')
    {
        if (is_ws(kids[i]))
        {
            i++;
            continue;
        }
        if (kids[i] == '/')
        {
            while (i < remaining && !is_delim(kids[i]))
            {
                i++;
            }
            continue;
        }
        long long kid = 0;
        size_t save = i;
        long long num = 0;
        if (parse_ref(kids + i, remaining - i, &num))
        {
            /* Avanza hasta despues del 'R'. */
            size_t j = i;
            long long a = 0;
            long long b = 0;
            parse_int(kids, remaining, &j, &a);
            while (j < remaining && is_ws(kids[j])) j++;
            parse_int(kids, remaining, &j, &b);
            while (j < remaining && is_ws(kids[j])) j++;
            if (j < remaining && kids[j] == 'R') j++;
            i = j;
            kid = num;
            collect_pages(doc, kid, pages, visited, depth + 1);
            continue;
        }
        i = save + 1;
    }
}

static void gather_pages(pdf_doc *doc, pdf_list *pages)
{
    pdf_list visited = { 0 };

    /* 1. Preferir el arbol de paginas del catalogo. */
    for (size_t i = 0; i < doc->count; ++i)
    {
        if (doc->items[i].from_objstm)
        {
            continue;
        }
        const unsigned char *d = NULL;
        size_t dlen = 0;
        if (find_dict(doc->items[i].data, doc->items[i].len, &d, &dlen) &&
                dict_type_is(d, dlen, "Catalog"))
        {
            const unsigned char *p = dict_find(d, dlen, "Pages");
            long long root = 0;
            if (p != NULL &&
                    parse_ref(p, (size_t)(d + dlen - p), &root))
            {
                collect_pages(doc, root, pages, &visited, 0);
            }
            break;
        }
    }
    if (pages->count > 0)
    {
        free(visited.items);
        return;
    }

    /* 2. Respaldo: cualquier /Pages del documento. */
    for (size_t i = 0; i < doc->count; ++i)
    {
        const unsigned char *d = NULL;
        size_t dlen = 0;
        if (find_dict(doc->items[i].data, doc->items[i].len, &d, &dlen) &&
                dict_type_is(d, dlen, "Pages"))
        {
            collect_pages(doc, doc->items[i].num, pages, &visited, 0);
            if (pages->count > 0)
            {
                break;
            }
        }
    }
    if (pages->count > 0)
    {
        free(visited.items);
        return;
    }

    /* 3. Ultimo recurso: todos los objetos /Page en orden de numero. */
    for (size_t i = 0; i < doc->count && pages->count < PDF_MAX_PAGES; ++i)
    {
        const unsigned char *d = NULL;
        size_t dlen = 0;
        if (!doc->items[i].from_objstm &&
                find_dict(doc->items[i].data, doc->items[i].len, &d, &dlen) &&
                dict_type_is(d, dlen, "Page"))
        {
            list_push(pages, doc->items[i].num);
        }
    }
    free(visited.items);
}

static void extract_page_text(pdf_doc *doc, long long page_num,
                              milector_strbuf *out)
{
    const pdf_object *page = find_object(doc, page_num);
    if (page == NULL)
    {
        return;
    }
    const unsigned char *d = NULL;
    size_t dlen = 0;
    if (!find_dict(page->data, page->len, &d, &dlen))
    {
        return;
    }
    const unsigned char *contents = dict_find(d, dlen, "Contents");
    if (contents == NULL)
    {
        return;
    }
    size_t remaining = (size_t)(d + dlen - contents);
    size_t i = 0;
    skip_ws(contents, remaining, &i);

    if (i < remaining && contents[i] == '[')
    {
        i++;
        while (i < remaining && contents[i] != ']')
        {
            if (is_ws(contents[i]))
            {
                i++;
                continue;
            }
            long long ref = 0;
            size_t save = i;
            if (parse_ref(contents + i, remaining - i, &ref))
            {
                const pdf_object *co = find_object(doc, ref);
                if (co != NULL)
                {
                    const unsigned char *data = NULL;
                    size_t len = 0;
                    int allocated = 0;
                    if (decode_stream(doc, co->data, co->len, &data, &len,
                                      &allocated))
                    {
                        extract_content(data, len, out);
                        if (allocated)
                        {
                            free((void *)data);
                        }
                    }
                }
                size_t j = i;
                long long a = 0;
                long long b = 0;
                parse_int(contents, remaining, &j, &a);
                while (j < remaining && is_ws(contents[j])) j++;
                parse_int(contents, remaining, &j, &b);
                while (j < remaining && is_ws(contents[j])) j++;
                if (j < remaining && contents[j] == 'R') j++;
                i = j;
                continue;
            }
            i = save + 1;
        }
        return;
    }

    long long ref = 0;
    if (parse_ref(contents + i, remaining - i, &ref))
    {
        const pdf_object *co = find_object(doc, ref);
        if (co != NULL)
        {
            const unsigned char *data = NULL;
            size_t len = 0;
            int allocated = 0;
            if (decode_stream(doc, co->data, co->len, &data, &len, &allocated))
            {
                extract_content(data, len, out);
                if (allocated)
                {
                    free((void *)data);
                }
            }
        }
    }
}

/* ------------------------------ carga ----------------------------------- */

static int read_file(const char *path, unsigned char **out, size_t *out_len)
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
    if (size <= 0)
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
    if (fread(data, 1, (size_t)size, file) != (size_t)size)
    {
        free(data);
        fclose(file);
        return 0;
    }
    fclose(file);
    data[size] = '\0';
    *out = data;
    *out_len = (size_t)size;
    return 1;
}

static void pdf_doc_free(pdf_doc *doc)
{
    for (size_t i = 0; i < doc->owned_count; ++i)
    {
        free(doc->owned[i]);
    }
    free(doc->owned);
    free(doc->items);
}

milector_error milector_pdf_load(const char *path, milector_reader *reader)
{
    if (path == NULL || reader == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    unsigned char *data = NULL;
    size_t len = 0;
    if (!read_file(path, &data, &len))
    {
        return MILECTOR_ERR_IO;
    }
    if (len < 8 || memcmp(data, "%PDF-", 5) != 0)
    {
        free(data);
        return MILECTOR_ERR_FORMAT;
    }

    pdf_doc doc;
    memset(&doc, 0, sizeof doc);
    collect_objects(&doc, data, len);

    /* Expande los objetos comprimidos en flujos /ObjStm. */
    size_t regular = doc.count;
    for (size_t i = 0; i < regular; ++i)
    {
        const unsigned char *d = NULL;
        size_t dlen = 0;
        if (find_dict(doc.items[i].data, doc.items[i].len, &d, &dlen) &&
                dict_type_is(d, dlen, "ObjStm"))
        {
            expand_object_stream(&doc, &doc.items[i]);
        }
    }

    qsort(doc.items, doc.count, sizeof *doc.items, compare_objects);

    pdf_list pages = { 0 };
    gather_pages(&doc, &pages);

    milector_strbuf text;
    milector_strbuf_init(&text);
    milector_chapter *chapters = NULL;
    size_t chapter_count = 0;
    size_t chapter_capacity = 0;

    for (size_t i = 0; i < pages.count; ++i)
    {
        if (chapter_count == chapter_capacity)
        {
            size_t next = chapter_capacity == 0 ? 16 : chapter_capacity * 2;
            milector_chapter *grown = realloc(chapters, next * sizeof *grown);
            if (grown == NULL)
            {
                break;
            }
            chapters = grown;
            chapter_capacity = next;
        }
        milector_chapter *chapter = &chapters[chapter_count];
        snprintf(chapter->title, sizeof chapter->title, "Pagina %zu", i + 1);
        chapter->offset = (long long)text.len;
        chapter_count++;

        size_t before = text.len;
        extract_page_text(&doc, pages.items[i], &text);
        if (text.len == before)
        {
            milector_strbuf_puts(&text,
                                 "(Esta pagina no contiene texto seleccionable.)");
            milector_strbuf_putc(&text, '\n');
        }
        else if (text.data[text.len - 1] != '\n')
        {
            milector_strbuf_putc(&text, '\n');
        }
        milector_strbuf_putc(&text, '\n');
    }

    /* Metadatos: /Title y /Author del diccionario de informacion. */
    for (size_t i = 0; i < doc.count; ++i)
    {
        const unsigned char *d = NULL;
        size_t dlen = 0;
        if (!find_dict(doc.items[i].data, doc.items[i].len, &d, &dlen))
        {
            continue;
        }
        if (reader->title[0] == '\0')
        {
            const unsigned char *t = dict_find(d, dlen, "Title");
            if (t != NULL)
            {
                decode_string_value(t, (size_t)(d + dlen - t), reader->title,
                                    sizeof reader->title);
            }
        }
        if (reader->author[0] == '\0')
        {
            const unsigned char *a = dict_find(d, dlen, "Author");
            if (a != NULL)
            {
                decode_string_value(a, (size_t)(d + dlen - a), reader->author,
                                    sizeof reader->author);
            }
        }
    }

    free(pages.items);
    size_t text_size = 0;
    char *content = milector_strbuf_detach(&text, &text_size);
    pdf_doc_free(&doc);
    free(data);

    if (content == NULL)
    {
        free(chapters);
        return MILECTOR_ERR_MEMORY;
    }

    milector_error err = milector_source_adopt_memory(
                             &reader->source, (unsigned char *)content, (long long)text_size);
    if (err != MILECTOR_OK)
    {
        free(content);
        free(chapters);
        return err;
    }

    reader->chapters = chapters;
    reader->chapter_count = chapter_count;
    reader->fixed_pages = 1;
    return MILECTOR_OK;
}
