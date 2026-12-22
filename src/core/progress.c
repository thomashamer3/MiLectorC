#include "milector/progress.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

milector_error milector_progress_load(milector_database *db,
                                      const char *book_id,
                                      milector_reading_progress *out)
{
    if (db == NULL || book_id == NULL || out == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    memset(out, 0, sizeof *out);
    out->ratio = 0.0;
    out->found = 0;
    snprintf(out->reading_mode, sizeof out->reading_mode, "%s",
             MILECTOR_READING_MODE_SCROLL);

    char location[MILECTOR_PROGRESS_LOCATION_MAX];
    char mode[MILECTOR_PROGRESS_MODE_MAX];
    double ratio = 0.0;

    milector_error err = milector_db_get_progress(
                             db, book_id, location, sizeof location, &ratio, mode, sizeof mode);

    if (err == MILECTOR_ERR_NOT_FOUND)
    {
        return MILECTOR_OK;
    }
    if (err != MILECTOR_OK)
    {
        return err;
    }

    out->found = 1;
    out->ratio = ratio;
    snprintf(out->location, sizeof out->location, "%s", location);
    snprintf(out->reading_mode, sizeof out->reading_mode, "%s",
             mode[0] != '\0' ? mode : MILECTOR_READING_MODE_SCROLL);
    return MILECTOR_OK;
}

milector_error milector_progress_save(milector_database *db,
                                      const char *book_id,
                                      const char *location, double ratio,
                                      const char *reading_mode)
{
    if (db == NULL || book_id == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    if (ratio < 0.0)
    {
        ratio = 0.0;
    }
    if (ratio > 1.0)
    {
        ratio = 1.0;
    }
    return milector_db_set_progress(db, book_id, location, ratio,
                                    reading_mode);
}

void milector_progress_format_offset(long long offset, char *out, size_t size)
{
    if (out == NULL || size == 0)
    {
        return;
    }
    snprintf(out, size, "%lld", offset);
}

milector_error milector_progress_parse_offset(const char *location,
        long long *out_offset)
{
    if (location == NULL || out_offset == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    char *end = NULL;
    long long value = strtoll(location, &end, 10);
    if (end == location || (end != NULL && *end != '\0') || value < 0)
    {
        return MILECTOR_ERR_FORMAT;
    }

    *out_offset = value;
    return MILECTOR_OK;
}

void milector_progress_format_page(long long page, char *out, size_t size)
{
    if (out == NULL || size == 0)
    {
        return;
    }
    if (page < 1)
    {
        page = 1;
    }
    snprintf(out, size, "p:%lld", page);
}

milector_error milector_progress_parse_page(const char *location,
        long long *out_page)
{
    if (location == NULL || out_page == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    if (location[0] != 'p' || location[1] != ':')
    {
        return MILECTOR_ERR_FORMAT;
    }

    char *end = NULL;
    long long value = strtoll(location + 2, &end, 10);
    if (end == location + 2 || (end != NULL && *end != '\0') || value < 1)
    {
        return MILECTOR_ERR_FORMAT;
    }

    *out_page = value;
    return MILECTOR_OK;
}
