#include "milector/html.h"

#include <stdio.h>
#include <stdlib.h>

#include "milector/html_text.h"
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

milector_error milector_html_load(const char *path, milector_reader *reader)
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

    milector_strbuf text;
    milector_strbuf_init(&text);
    milector_html_to_text((const char *)data, len, &text);
    milector_xml_tag_text((const char *)data, len, "title", reader->title,
                          sizeof reader->title);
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
