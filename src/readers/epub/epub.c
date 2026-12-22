#include "milector/epub.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/html_text.h"
#include "milector/strbuf.h"
#include "milector/unzip.h"

#define EPUB_MAX_ITEMS 1024

typedef struct
{
    char id[160];
    char href[512];
} manifest_item;

static void trim(char *s)
{
    size_t n = strlen(s);
    size_t start = 0;
    while (start < n && isspace((unsigned char)s[start]))
    {
        start++;
    }
    size_t end = n;
    while (end > start && isspace((unsigned char)s[end - 1]))
    {
        end--;
    }
    memmove(s, s + start, end - start);
    s[end - start] = '\0';
}

static int find_tag_text(const char *xml, const char *tag, char *out,
                         size_t size)
{
    char open[64];
    char close[64];
    snprintf(open, sizeof open, "<%s", tag);
    snprintf(close, sizeof close, "</%s", tag);

    const char *p = strstr(xml, open);
    if (p == NULL)
    {
        return 0;
    }
    const char *gt = strchr(p, '>');
    if (gt == NULL)
    {
        return 0;
    }
    const char *start = gt + 1;
    const char *end = strstr(start, close);
    if (end == NULL)
    {
        return 0;
    }
    size_t len = (size_t)(end - start);
    if (len >= size)
    {
        len = size - 1;
    }
    memcpy(out, start, len);
    out[len] = '\0';
    trim(out);
    return 1;
}

static int extract_attr(const char *tag, const char *attr, char *out,
                        size_t size)
{
    size_t alen = strlen(attr);
    const char *p = tag;

    while ((p = strstr(p, attr)) != NULL)
    {
        if (p > tag && !(p[-1] == ' ' || p[-1] == '\t' || p[-1] == '\n' ||
                         p[-1] == '\r' || p[-1] == '<'))
        {
            p++;
            continue;
        }
        const char *q = p + alen;
        while (*q == ' ' || *q == '\t')
        {
            q++;
        }
        if (*q != '=')
        {
            p++;
            continue;
        }
        q++;
        while (*q == ' ' || *q == '\t')
        {
            q++;
        }
        char quote = 0;
        if (*q == '"' || *q == '\'')
        {
            quote = *q;
            q++;
        }
        const char *e = q;
        if (quote != 0)
        {
            while (*e != '\0' && *e != quote)
            {
                e++;
            }
        }
        else
        {
            while (*e != '\0' && *e != ' ' && *e != '>' && *e != '/')
            {
                e++;
            }
        }
        size_t len = (size_t)(e - q);
        if (len >= size)
        {
            len = size - 1;
        }
        memcpy(out, q, len);
        out[len] = '\0';
        return 1;
    }
    return 0;
}

static void path_dirname(const char *path, char *out, size_t size)
{
    const char *slash = strrchr(path, '/');
    if (slash == NULL)
    {
        out[0] = '\0';
        return;
    }
    size_t len = (size_t)(slash - path);
    if (len >= size)
    {
        len = size - 1;
    }
    memcpy(out, path, len);
    out[len] = '\0';
}

static void normalize_path(const char *input, char *out, size_t size)
{
    char copy[1024];
    snprintf(copy, sizeof copy, "%s", input);

    const char *segments[256];
    int count = 0;
    char *p = copy;
    while (*p != '\0')
    {
        while (*p == '/')
        {
            p++;
        }
        if (*p == '\0')
        {
            break;
        }
        char *start = p;
        while (*p != '\0' && *p != '/')
        {
            p++;
        }
        if (*p != '\0')
        {
            *p++ = '\0';
        }
        if (strcmp(start, ".") == 0)
        {
            continue;
        }
        if (strcmp(start, "..") == 0)
        {
            if (count > 0)
            {
                count--;
            }
            continue;
        }
        if (count < 256)
        {
            segments[count++] = start;
        }
    }

    size_t used = 0;
    out[0] = '\0';
    for (int i = 0; i < count; ++i)
    {
        size_t slen = strlen(segments[i]);
        if (used + (i > 0 ? 1u : 0u) + slen + 1 > size)
        {
            break;
        }
        if (i > 0)
        {
            out[used++] = '/';
        }
        memcpy(out + used, segments[i], slen);
        used += slen;
        out[used] = '\0';
    }
}

static const char *manifest_lookup(const manifest_item *items, size_t count,
                                   const char *id)
{
    for (size_t i = 0; i < count; ++i)
    {
        if (strcmp(items[i].id, id) == 0)
        {
            return items[i].href;
        }
    }
    return NULL;
}

static void parse_manifest(const char *opf, manifest_item *items,
                           size_t *out_count)
{
    size_t count = 0;
    const char *p = opf;
    while ((p = strstr(p, "<item")) != NULL && count < EPUB_MAX_ITEMS)
    {
        if (strncmp(p, "<itemref", 8) == 0)
        {
            p += 8;
            continue;
        }
        char id[160];
        char href[512];
        if (extract_attr(p, "id", id, sizeof id) &&
                extract_attr(p, "href", href, sizeof href))
        {
            snprintf(items[count].id, sizeof items[count].id, "%s", id);
            snprintf(items[count].href, sizeof items[count].href, "%s", href);
            count++;
        }
        const char *gt = strchr(p, '>');
        p = gt != NULL ? gt + 1 : p + 5;
    }
    *out_count = count;
}

static int find_rootfile(const char *container, char *out, size_t size)
{
    const char *p = strstr(container, "rootfile");
    if (p == NULL)
    {
        return 0;
    }
    return extract_attr(p, "full-path", out, size);
}

static void append_chapter(milector_strbuf *text, milector_chapter **chapters,
                           size_t *count, size_t *capacity, const char *title,
                           const char *xhtml, size_t xhtml_len)
{
    if (*count == *capacity)
    {
        size_t next = *capacity == 0 ? 16 : *capacity * 2;
        milector_chapter *grown = realloc(*chapters, next * sizeof *grown);
        if (grown == NULL)
        {
            return;
        }
        *chapters = grown;
        *capacity = next;
    }

    milector_chapter *chapter = &(*chapters)[*count];
    snprintf(chapter->title, sizeof chapter->title, "%s", title);
    chapter->offset = (long long)text->len;
    (*count)++;

    milector_strbuf_puts(text, title);
    milector_strbuf_puts(text, "\n\n");
    milector_html_to_text(xhtml, xhtml_len, text);
    milector_strbuf_puts(text, "\n");
}

milector_error milector_epub_load(const char *path, milector_reader *reader)
{
    milector_zip *zip = NULL;
    milector_error err = milector_zip_open(path, &zip);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    unsigned char *container = NULL;
    size_t container_size = 0;
    err = milector_zip_read(zip, "META-INF/container.xml", &container,
                            &container_size);
    if (err != MILECTOR_OK)
    {
        milector_zip_close(zip);
        return MILECTOR_ERR_FORMAT;
    }

    char opf_path[512];
    int ok = find_rootfile((const char *)container, opf_path, sizeof opf_path);
    free(container);
    if (!ok || opf_path[0] == '\0')
    {
        milector_zip_close(zip);
        return MILECTOR_ERR_FORMAT;
    }

    unsigned char *opf_data = NULL;
    size_t opf_size = 0;
    err = milector_zip_read(zip, opf_path, &opf_data, &opf_size);
    if (err != MILECTOR_OK)
    {
        milector_zip_close(zip);
        return err;
    }
    const char *opf = (const char *)opf_data;

    find_tag_text(opf, "dc:title", reader->title, sizeof reader->title);
    find_tag_text(opf, "dc:creator", reader->author, sizeof reader->author);
    find_tag_text(opf, "dc:language", reader->language, sizeof reader->language);

    char base[512];
    path_dirname(opf_path, base, sizeof base);

    manifest_item *items = malloc(EPUB_MAX_ITEMS * sizeof *items);
    if (items == NULL)
    {
        free(opf_data);
        milector_zip_close(zip);
        return MILECTOR_ERR_MEMORY;
    }
    size_t item_count = 0;
    parse_manifest(opf, items, &item_count);

    milector_strbuf text;
    milector_strbuf_init(&text);
    milector_chapter *chapters = NULL;
    size_t chapter_count = 0;
    size_t chapter_capacity = 0;

    const char *p = opf;
    int index = 0;
    while ((p = strstr(p, "<itemref")) != NULL)
    {
        char idref[160];
        if (extract_attr(p, "idref", idref, sizeof idref))
        {
            const char *href = manifest_lookup(items, item_count, idref);
            if (href != NULL)
            {
                char combined[1024];
                snprintf(combined, sizeof combined, "%s/%s",
                         base[0] != '\0' ? base : "", href);
                char full[1024];
                normalize_path(combined, full, sizeof full);

                unsigned char *xhtml = NULL;
                size_t xhtml_size = 0;
                if (milector_zip_read(zip, full, &xhtml, &xhtml_size) ==
                        MILECTOR_OK)
                {
                    char title[MILECTOR_CHAPTER_TITLE_MAX];
                    if (!find_tag_text((const char *)xhtml, "title", title,
                                       sizeof title) ||
                            title[0] == '\0')
                    {
                        snprintf(title, sizeof title, "Capitulo %d", index + 1);
                    }
                    append_chapter(&text, &chapters, &chapter_count,
                                   &chapter_capacity, title,
                                   (const char *)xhtml, xhtml_size);
                    free(xhtml);
                }
            }
        }
        p += 8;
        index++;
    }

    free(items);
    free(opf_data);

    size_t text_size = 0;
    char *content = milector_strbuf_detach(&text, &text_size);
    if (content == NULL)
    {
        free(chapters);
        milector_zip_close(zip);
        return MILECTOR_ERR_MEMORY;
    }

    err = milector_source_adopt_memory(&reader->source,
                                       (unsigned char *)content,
                                       (long long)text_size);
    if (err != MILECTOR_OK)
    {
        free(content);
        free(chapters);
        milector_zip_close(zip);
        return err;
    }

    reader->chapters = chapters;
    reader->chapter_count = chapter_count;
    milector_zip_close(zip);
    return MILECTOR_OK;
}
