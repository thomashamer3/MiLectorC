#include "milector/odt.h"

#include <stdlib.h>

#include "milector/html_text.h"
#include "milector/strbuf.h"
#include "milector/unzip.h"

static void append_entry_text(milector_zip *zip, const char *name,
                              milector_strbuf *text)
{
    unsigned char *data = NULL;
    size_t len = 0;
    if (milector_zip_read(zip, name, &data, &len) == MILECTOR_OK)
    {
        milector_html_to_text((const char *)data, len, text);
        free(data);
    }
}

static void read_metadata(milector_zip *zip, const char *entry,
                          milector_reader *reader)
{
    unsigned char *data = NULL;
    size_t len = 0;
    if (milector_zip_read(zip, entry, &data, &len) != MILECTOR_OK)
    {
        return;
    }
    const char *xml = (const char *)data;
    milector_xml_tag_text(xml, len, "dc:title", reader->title,
                          sizeof reader->title);
    if (!milector_xml_tag_text(xml, len, "meta:initial-creator", reader->author,
                               sizeof reader->author))
    {
        milector_xml_tag_text(xml, len, "dc:creator", reader->author,
                              sizeof reader->author);
    }
    milector_xml_tag_text(xml, len, "dc:language", reader->language,
                          sizeof reader->language);
    free(data);
}

milector_error milector_odt_load(const char *path, milector_reader *reader)
{
    if (path == NULL || reader == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_zip *zip = NULL;
    milector_error err = milector_zip_open(path, &zip);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    milector_strbuf text;
    milector_strbuf_init(&text);
    append_entry_text(zip, "content.xml", &text);
    if (text.len == 0)
    {
        milector_strbuf_free(&text);
        milector_zip_close(zip);
        return MILECTOR_ERR_FORMAT;
    }
    read_metadata(zip, "meta.xml", reader);
    milector_zip_close(zip);

    size_t text_size = 0;
    char *content = milector_strbuf_detach(&text, &text_size);
    if (content == NULL)
    {
        return MILECTOR_ERR_MEMORY;
    }
    err = milector_source_adopt_memory(&reader->source,
                                       (unsigned char *)content,
                                       (long long)text_size);
    if (err != MILECTOR_OK)
    {
        free(content);
    }
    return err;
}
