#include "milector/format.h"

#include <ctype.h>
#include <string.h>

static int contains_ci(const unsigned char *data, size_t size,
                       const char *needle)
{
    size_t nlen = strlen(needle);
    if (nlen == 0 || nlen > size)
    {
        return 0;
    }
    for (size_t i = 0; i + nlen <= size; ++i)
    {
        size_t j = 0;
        while (j < nlen &&
                tolower((unsigned char)data[i + j]) ==
                tolower((unsigned char)needle[j]))
        {
            ++j;
        }
        if (j == nlen)
        {
            return 1;
        }
    }
    return 0;
}

static int starts_with(const unsigned char *data, size_t size,
                       const char *prefix)
{
    size_t plen = strlen(prefix);
    return size >= plen && memcmp(data, prefix, plen) == 0;
}

static const char *extension_of(const char *path)
{
    if (path == NULL)
    {
        return "";
    }
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    const char *back = strrchr(path, '\\');
    if (slash == NULL || (back != NULL && back > slash))
    {
        slash = back;
    }
    if (dot == NULL || (slash != NULL && dot < slash))
    {
        return "";
    }
    return dot + 1;
}

static int equals_ci(const char *a, const char *b)
{
    while (*a && *b)
    {
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b))
        {
            return 0;
        }
        ++a;
        ++b;
    }
    return *a == '\0' && *b == '\0';
}

static const char *format_from_extension(const char *ext)
{
    static const struct
    {
        const char *ext;
        const char *format;
    } table[] =
    {
        { "txt", "txt" },   { "text", "txt" }, { "md", "md" },
        { "markdown", "md" }, { "epub", "epub" }, { "pdf", "pdf" },
        { "html", "html" }, { "htm", "html" }, { "xhtml", "html" },
        { "docx", "docx" }, { "odt", "odt" },   { "rtf", "rtf" },
        { "fb2", "fb2" },   { "csv", "csv" },
    };

    for (size_t i = 0; i < sizeof table / sizeof table[0]; ++i)
    {
        if (equals_ci(ext, table[i].ext))
        {
            return table[i].format;
        }
    }
    return NULL;
}

static int looks_like_text(const unsigned char *data, size_t size)
{
    if (size == 0)
    {
        return 1;
    }
    for (size_t i = 0; i < size; ++i)
    {
        unsigned char c = data[i];
        if (c == 0)
        {
            return 0;
        }
        /* Acepta tabulador, salto de linea, retorno y ASCII imprimible. */
        if (c < 0x09 || (c > 0x0d && c < 0x20))
        {
            return 0;
        }
    }
    return 1;
}

const char *milector_detect_format(const char *path,
                                   const unsigned char *data,
                                   size_t size)
{
    if (data == NULL)
    {
        size = 0;
    }

    /* Firmas por contenido (mayor prioridad que la extension). */
    if (starts_with(data, size, "%PDF-"))
    {
        return "pdf";
    }
    if (size >= 4 && data[0] == 'P' && data[1] == 'K' && data[2] == 3 &&
            data[3] == 4)
    {
        /* Los nombres de las entradas ZIP siempre van sin comprimir. */
        if (contains_ci(data, size, "META-INF/container.xml") ||
                contains_ci(data, size, "application/epub+zip") ||
                contains_ci(data, size, "epub"))
        {
            return "epub";
        }
        if (contains_ci(data, size, "word/document.xml") ||
                contains_ci(data, size, "word/") ||
                contains_ci(data, size, "worddocument"))
        {
            return "docx";
        }
        if (contains_ci(data, size, "opendocument.text") ||
                (contains_ci(data, size, "content.xml") &&
                 contains_ci(data, size, "META-INF/manifest.xml")))
        {
            return "odt";
        }
        return "unknown";
    }
    if (starts_with(data, size, "{\\rtf"))
    {
        return "rtf";
    }
    if (starts_with(data, size, "<!DOCTYPE html") ||
            starts_with(data, size, "<!doctype html") ||
            starts_with(data, size, "<html") || starts_with(data, size, "<HTML"))
    {
        return "html";
    }
    if (contains_ci(data, size, "<FictionBook"))
    {
        return "fb2";
    }

    /* Respaldo por extension. */
    const char *by_ext = format_from_extension(extension_of(path));
    if (by_ext != NULL)
    {
        return by_ext;
    }

    /* Heuristica final: contenido textual sin bytes de control. */
    if (looks_like_text(data, size))
    {
        return "txt";
    }

    return "unknown";
}

const char *milector_format_extension(const char *format)
{
    if (format == NULL)
    {
        return "bin";
    }
    if (strcmp(format, "txt") == 0) return "txt";
    if (strcmp(format, "md") == 0) return "md";
    if (strcmp(format, "epub") == 0) return "epub";
    if (strcmp(format, "pdf") == 0) return "pdf";
    if (strcmp(format, "html") == 0) return "html";
    if (strcmp(format, "docx") == 0) return "docx";
    if (strcmp(format, "odt") == 0) return "odt";
    if (strcmp(format, "rtf") == 0) return "rtf";
    if (strcmp(format, "fb2") == 0) return "fb2";
    if (strcmp(format, "csv") == 0) return "csv";
    return "bin";
}

int milector_format_is_supported(const char *format)
{
    if (format == NULL)
    {
        return 0;
    }
    static const char *const supported[] =
    {
        "txt", "csv", "md", "epub", "pdf", "html", "docx", "odt", "rtf"
    };
    for (size_t i = 0; i < sizeof supported / sizeof supported[0]; ++i)
    {
        if (strcmp(format, supported[i]) == 0)
        {
            return 1;
        }
    }
    return 0;
}
