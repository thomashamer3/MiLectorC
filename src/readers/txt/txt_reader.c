#include "milector/reader.h"

#include <stdlib.h>
#include <string.h>

#include "milector/epub.h"
#include "milector/docx.h"
#include "milector/format.h"
#include "milector/html.h"
#include "milector/markdown.h"
#include "milector/odt.h"
#include "milector/pdf.h"
#include "milector/rtf.h"

#define READER_HEADER_SIZE 4096

milector_error milector_reader_open(const char *path,
                                    milector_reader **out_reader)
{
    if (path == NULL || out_reader == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_reader *reader = calloc(1, sizeof *reader);
    if (reader == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }

    snprintf(reader->path, sizeof reader->path, "%s", path);

    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        free(reader);
        return MILECTOR_ERR_NOT_FOUND;
    }
    unsigned char header[READER_HEADER_SIZE];
    size_t header_len = fread(header, 1, sizeof header, file);
    fclose(file);

    const char *format = milector_detect_format(path, header, header_len);
    snprintf(reader->format, sizeof reader->format, "%s", format);

    milector_error err;
    if (strcmp(format, "txt") == 0 || strcmp(format, "csv") == 0)
    {
        err = milector_source_open(&reader->source, path);
    }
    else if (strcmp(format, "md") == 0)
    {
        err = milector_markdown_load(path, reader);
    }
    else if (strcmp(format, "epub") == 0)
    {
        err = milector_epub_load(path, reader);
    }
    else if (strcmp(format, "pdf") == 0)
    {
        err = milector_pdf_load(path, reader);
    }
    else if (strcmp(format, "html") == 0)
    {
        err = milector_html_load(path, reader);
    }
    else if (strcmp(format, "docx") == 0)
    {
        err = milector_docx_load(path, reader);
    }
    else if (strcmp(format, "odt") == 0)
    {
        err = milector_odt_load(path, reader);
    }
    else if (strcmp(format, "rtf") == 0)
    {
        err = milector_rtf_load(path, reader);
    }
    else
    {
        free(reader);
        return MILECTOR_ERR_UNSUPPORTED;
    }

    if (err != MILECTOR_OK)
    {
        milector_reader_free(reader);
        return err;
    }

    *out_reader = reader;
    return MILECTOR_OK;
}

void milector_reader_free(milector_reader *reader)
{
    if (reader == NULL)
    {
        return;
    }
    milector_source_close(&reader->source);
    free(reader->chapters);
    free(reader);
}
