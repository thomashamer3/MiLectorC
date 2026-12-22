#include "milector/pager.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "milector/progress.h"
#include "milector/reader.h"
#include "milector/terminal.h"
#include "milector/text_layout.h"

static int history_push(long long **history, size_t *length, size_t *capacity,
                        long long value)
{
    if (*length == *capacity)
    {
        size_t next_cap = *capacity == 0 ? 32 : *capacity * 2;
        long long *grown = realloc(*history, next_cap * sizeof **history);
        if (grown == NULL)
        {
            return -1;
        }
        *history = grown;
        *capacity = next_cap;
    }
    (*history)[(*length)++] = value;
    return 0;
}

static int key_matches(int c, const char *chars)
{
    for (const char *p = chars; *p != '\0'; ++p)
    {
        if (c == *p)
        {
            return 1;
        }
    }
    return 0;
}

static size_t current_chapter(const milector_reader *reader, long long start)
{
    size_t index = 0;
    for (size_t i = 0; i < reader->chapter_count; ++i)
    {
        if (reader->chapters[i].offset <= start)
        {
            index = i;
        }
        else
        {
            break;
        }
    }
    return index;
}

milector_error milector_pager_run(milector_library *library,
                                  const milector_book *book,
                                  const milector_pager_options *options)
{
    if (library == NULL || book == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_pager_options opts = { 0, 0, 0, 0, 0 };
    if (options != NULL)
    {
        opts = *options;
    }

    if (!milector_path_is_safe(book->relative_path))
    {
        return MILECTOR_ERR_PATH;
    }

    char abs_path[MILECTOR_PATH_MAX];
    milector_error err = milector_path_join(abs_path, sizeof abs_path,
                                            library->paths.root,
                                            book->relative_path);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    milector_reader *reader = NULL;
    err = milector_reader_open(abs_path, &reader);
    if (err != MILECTOR_OK)
    {
        return err;
    }

    long long size = milector_source_size(&reader->source);
    if (size <= 0)
    {
        printf("El documento esta vacio.\n");
        milector_library_set_status(library, book->id, "finished");
        milector_reader_free(reader);
        return MILECTOR_OK;
    }

    int page_mode = reader->fixed_pages && reader->chapter_count > 0;

    long long start = 0;
    if (opts.has_start && opts.start_offset >= 0 && opts.start_offset < size)
    {
        start = opts.start_offset;
    }
    else
    {
        milector_reading_progress progress;
        if (milector_library_progress_load(library, book->id, &progress) ==
                MILECTOR_OK &&
                progress.found)
        {
            long long loaded = -1;
            if (page_mode)
            {
                long long page = 0;
                if (milector_progress_parse_page(progress.location, &page) ==
                        MILECTOR_OK &&
                        page >= 1 &&
                        page <= (long long)reader->chapter_count)
                {
                    loaded = reader->chapters[page - 1].offset;
                }
            }
            if (loaded < 0)
            {
                long long offset = 0;
                if (milector_progress_parse_offset(progress.location,
                                                   &offset) == MILECTOR_OK)
                {
                    loaded = offset;
                }
            }
            if (loaded >= 0 && loaded < size)
            {
                start = loaded;
            }
        }
    }

    long long *history = NULL;
    size_t history_len = 0;
    size_t history_cap = 0;
    int reached_end = 0;
    int failed = 0;

    milector_terminal_init();

    int ui = milector_terminal_is_interactive();
    int interactive = ui;

    time_t session_start = time(NULL);

    for (;;)
    {
        milector_terminal_size term;
        milector_terminal_size_get(&term);
        if (opts.width > 0)
        {
            term.columns = opts.width;
        }
        if (opts.height > 0)
        {
            term.rows = opts.height;
        }

        int columns = term.columns - 2;
        if (columns < 10)
        {
            columns = 10;
        }
        if (columns > 4096)
        {
            columns = 4096;
        }
        int rows = term.rows - 3;
        if (rows < 1)
        {
            rows = 1;
        }

        size_t capacity = (size_t)rows * ((size_t)columns * 4 + 1) + 2;
        char *page = malloc(capacity);
        if (page == NULL)
        {
            fprintf(stderr, "Error: sin memoria para la pagina.\n");
            failed = 1;
            break;
        }

        long long next = start;
        int eof = 0;
        err = milector_layout_page(&reader->source, start, columns, rows, page,
                                   capacity, &next, &eof);
        if (err != MILECTOR_OK)
        {
            free(page);
            fprintf(stderr, "Error al paginar: %s\n",
                    milector_error_message(err));
            failed = 1;
            break;
        }

        size_t page_index = page_mode ? current_chapter(reader, start) : 0;
        long long page_end = size;
        if (page_mode)
        {
            page_end = page_index + 1 < reader->chapter_count
                       ? reader->chapters[page_index + 1].offset
                       : size;
            if (next > page_end)
            {
                next = page_end;
            }
        }
        int page_done = page_mode ? (next >= page_end) : eof;
        reached_end = next >= size;

        double ratio = (double)start / (double)size;

        if (!opts.once && ui)
        {
            milector_terminal_clear();
        }
        if (page_mode)
        {
            printf("MiLectorC - %s [%s]  Pagina %zu/%zu  %.1f%%  (%lld/%lld)\n\n",
                   book->title, book->format, page_index + 1,
                   reader->chapter_count, ratio * 100.0, start, size);
        }
        else
        {
            printf("MiLectorC - %s [%s]  %.1f%%  (%lld/%lld)\n\n", book->title,
                   book->format, ratio * 100.0, start, size);
        }
        printf("%s", page);
        if (!opts.once && ui)
        {
            printf("\n[n] siguiente  [p] anterior  [g] inicio  [G] fin"
                   "  [ [/] ] capitulo  [q] salir\n");
        }
        fflush(stdout);
        free(page);

        if (opts.once)
        {
            printf("offset=%lld next=%lld eof=%d\n", start, next, eof);
            break;
        }

        milector_key key = MILECTOR_KEY_NONE;
        int c = 0;
        if (interactive)
        {
            key = milector_terminal_read_key();
            c = milector_terminal_last_char();
            if (key == MILECTOR_KEY_EOF)
            {
                /* Sin consola interactiva: se pasa a entrada por lineas. */
                interactive = 0;
            }
        }
        if (!interactive)
        {
            char line[64];
            printf("\nComando [n] seguir [p] anterior [g] inicio [G] fin"
                   " [ [/] ] capitulo [q] salir: ");
            fflush(stdout);
            if (fgets(line, sizeof line, stdin) == NULL)
            {
                key = MILECTOR_KEY_EOF;
            }
            else if (line[0] == '\n' || line[0] == '\0')
            {
                key = MILECTOR_KEY_ENTER;
            }
            else
            {
                key = MILECTOR_KEY_CHAR;
                c = (unsigned char)line[0];
            }
        }
        if (key == MILECTOR_KEY_EOF)
        {
            break;
        }

        if (key == MILECTOR_KEY_ESCAPE ||
                (key == MILECTOR_KEY_CHAR && key_matches(c, "qQ")))
        {
            break;
        }
        if (key == MILECTOR_KEY_DOWN || key == MILECTOR_KEY_RIGHT ||
                key == MILECTOR_KEY_PAGE_DOWN || key == MILECTOR_KEY_ENTER ||
                (key == MILECTOR_KEY_CHAR && key_matches(c, "nN j")))
        {
            if (next < size)
            {
                history_push(&history, &history_len, &history_cap, start);
                start = page_mode && page_done ? page_end : next;
            }
        }
        else if (key == MILECTOR_KEY_UP || key == MILECTOR_KEY_LEFT ||
                 key == MILECTOR_KEY_PAGE_UP ||
                 (key == MILECTOR_KEY_CHAR && key_matches(c, "pPk")))
        {
            if (history_len > 0)
            {
                start = history[--history_len];
            }
        }
        else if (key == MILECTOR_KEY_HOME ||
                 (key == MILECTOR_KEY_CHAR && c == 'g'))
        {
            if (start != 0)
            {
                history_push(&history, &history_len, &history_cap, start);
                start = 0;
            }
        }
        else if (key == MILECTOR_KEY_END ||
                 (key == MILECTOR_KEY_CHAR && c == 'G'))
        {
            long long target = start;
            if (page_mode && reader->chapter_count > 0)
            {
                target = reader->chapters[reader->chapter_count - 1].offset;
            }
            else
            {
                long long last = 0;
                if (milector_layout_find_last(&reader->source, columns, rows,
                                              &last) == MILECTOR_OK)
                {
                    target = last;
                }
            }
            if (target != start)
            {
                history_push(&history, &history_len, &history_cap, start);
                start = target;
            }
        }
        else if ((key == MILECTOR_KEY_CHAR && c == ']') &&
                 reader->chapter_count > 0)
        {
            size_t chapter = current_chapter(reader, start);
            if (chapter + 1 < reader->chapter_count)
            {
                long long target = reader->chapters[chapter + 1].offset;
                history_push(&history, &history_len, &history_cap, start);
                start = target;
            }
        }
        else if ((key == MILECTOR_KEY_CHAR && c == '[') &&
                 reader->chapter_count > 0)
        {
            size_t chapter = current_chapter(reader, start);
            long long target;
            if (reader->chapters[chapter].offset < start)
            {
                target = reader->chapters[chapter].offset;
            }
            else if (chapter > 0)
            {
                target = reader->chapters[chapter - 1].offset;
            }
            else
            {
                target = start;
            }
            if (target != start)
            {
                history_push(&history, &history_len, &history_cap, start);
                start = target;
            }
        }
        else if (key == MILECTOR_KEY_CHAR && c == 'b')
        {
            char bookmark_location[MILECTOR_PROGRESS_LOCATION_MAX];
            if (page_mode)
            {
                size_t chapter_index = current_chapter(reader, start);
                milector_progress_format_page((long long)chapter_index + 1,
                                              bookmark_location,
                                              sizeof bookmark_location);
            }
            else
            {
                milector_progress_format_offset(start, bookmark_location,
                                                sizeof bookmark_location);
            }
            milector_library_add_bookmark(library, book->id, bookmark_location,
                                          NULL, NULL);
        }
    }

    milector_terminal_shutdown();

    long long session_duration = (long long)(time(NULL) - session_start);
    milector_library_add_session(library, book->id, session_duration);

    double final_ratio = (double)start / (double)size;
    char location[MILECTOR_PROGRESS_LOCATION_MAX];
    if (page_mode)
    {
        size_t page_index = current_chapter(reader, start);
        milector_progress_format_page((long long)page_index + 1, location,
                                      sizeof location);
    }
    else
    {
        milector_progress_format_offset(start, location, sizeof location);
    }
    milector_library_progress_save(library, book->id, location, final_ratio,
                                   MILECTOR_READING_MODE_PAGED);
    milector_library_set_status(library, book->id,
                                (final_ratio >= 1.0 || reached_end)
                                ? "finished"
                                : "reading");

    free(history);
    milector_reader_free(reader);

    if (opts.once)
    {
        printf("Progreso guardado en %lld/%lld (%.1f%%).\n", start, size,
               final_ratio * 100.0);
    }

    return failed ? MILECTOR_ERR_IO : MILECTOR_OK;
}
