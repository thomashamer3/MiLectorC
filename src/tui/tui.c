/*
 * Interfaz interactiva de MiLectorC.
 *
 * El diseno es de consola clasica: cada pantalla imprime su contenido y un
 * menu numerado; el usuario escribe un numero y la pantalla se vuelve a
 * imprimir debajo (desplazamiento natural). No se limpia ni se redibuja la
 * consola automaticamente, salvo que el usuario elija la opcion "Limpiar
 * consola".
 */
#include "milector/tui.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/format.h"
#include "milector/pager.h"
#include "milector/terminal.h"

#define TUI_SEARCH_MAX 128
#define TUI_PROMPT_MAX 512
#define TUI_MAX_FORMATS 32

typedef struct book_list
{
    milector_book *items;
    size_t count;
    size_t capacity;
} book_list;

typedef struct collection_list
{
    milector_collection *items;
    size_t count;
    size_t capacity;
} collection_list;

typedef struct tui_state
{
    milector_book_query query;
    char search[TUI_SEARCH_MAX];
    int status_cycle; /* 0 = todos, 1 = unread, 2 = reading, 3 = finished */
    int favorite_only;
    int sort_cycle;
    int descending;
    long long collection_id;
    char collection_name[MILECTOR_COLLECTION_NAME_MAX];
} tui_state;

typedef struct format_tally
{
    char name[32];
    long long count;
} format_tally;

typedef struct library_stats
{
    long long total;
    long long unread;
    long long reading;
    long long finished;
    long long favorites;
    format_tally formats[TUI_MAX_FORMATS];
    size_t format_count;
} library_stats;

/* ---------------------------------------------------------------- */
/* Listas                                                           */
/* ---------------------------------------------------------------- */

static void list_append(const milector_book *book, void *user_data)
{
    book_list *list = user_data;
    if (list->count == list->capacity)
    {
        size_t next = list->capacity == 0 ? 32 : list->capacity * 2;
        milector_book *grown = realloc(list->items, next * sizeof *grown);
        if (grown == NULL)
        {
            return;
        }
        list->items = grown;
        list->capacity = next;
    }
    list->items[list->count++] = *book;
}

static void list_free(book_list *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

static void collection_append(const milector_collection *collection,
                              void *user_data)
{
    collection_list *list = user_data;
    if (list->count == list->capacity)
    {
        size_t next = list->capacity == 0 ? 16 : list->capacity * 2;
        milector_collection *grown =
            realloc(list->items, next * sizeof *grown);
        if (grown == NULL)
        {
            return;
        }
        list->items = grown;
        list->capacity = next;
    }
    list->items[list->count++] = *collection;
}

static void collection_list_free(collection_list *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

/* ---------------------------------------------------------------- */
/* Estado de la consulta                                            */
/* ---------------------------------------------------------------- */

static const char *status_for_cycle(int cycle)
{
    switch (cycle)
    {
    case 1:
        return "unread";
    case 2:
        return "reading";
    case 3:
        return "finished";
    default:
        return NULL;
    }
}

static const char *status_label(int cycle)
{
    switch (cycle)
    {
    case 1:
        return "pendiente";
    case 2:
        return "en curso";
    case 3:
        return "terminado";
    default:
        return "todos";
    }
}

static const char *sort_name(int cycle)
{
    switch (cycle)
    {
    case 1:
        return "autor";
    case 2:
        return "importado";
    case 3:
        return "ultima lectura";
    case 4:
        return "estado";
    default:
        return "por ID (estado)";
    }
}

static void state_init(tui_state *state)
{
    memset(state, 0, sizeof *state);
    snprintf(state->collection_name, sizeof state->collection_name, "todas");
}

static void apply_state(tui_state *state)
{
    state->query.text = state->search[0] != '\0' ? state->search : NULL;
    state->query.status = status_for_cycle(state->status_cycle);
    state->query.favorite_only = state->favorite_only;
    switch (state->sort_cycle)
    {
    case 1:
        state->query.sort = MILECTOR_SORT_AUTHOR;
        break;
    case 2:
        state->query.sort = MILECTOR_SORT_IMPORTED;
        break;
    case 3:
        state->query.sort = MILECTOR_SORT_LAST_OPENED;
        break;
    case 4:
        state->query.sort = MILECTOR_SORT_STATUS;
        break;
    default:
        state->query.sort = MILECTOR_SORT_STATUS_GROUP;
        break;
    }
    state->query.descending = state->descending;
    state->query.collection_id = state->collection_id;
    state->query.format = NULL;
}

static void reload(milector_library *library, tui_state *state,
                   book_list *list)
{
    list_free(list);
    apply_state(state);
    milector_library_query(library, &state->query, list_append, list);
}

/* ---------------------------------------------------------------- */
/* Entrada de datos                                                 */
/* ---------------------------------------------------------------- */

static int edit_line(const char *prompt, char *buffer, size_t size, int reset)
{
    if (reset || buffer[0] == '\0')
    {
        buffer[0] = '\0';
    }
    size_t length = strlen(buffer);
    if (length >= size)
    {
        length = size - 1;
        buffer[length] = '\0';
    }
    size_t cursor = length;

    for (;;)
    {
        printf("\r\x1b[K%s%s", prompt, buffer);
        if (cursor < length)
        {
            printf("\x1b[%zuD", length - cursor);
        }
        fflush(stdout);

        milector_key key = milector_terminal_read_key();
        int c = milector_terminal_last_char();

        if (key == MILECTOR_KEY_ENTER)
        {
            printf("\n");
            return 0;
        }
        if (key == MILECTOR_KEY_ESCAPE)
        {
            printf("\n");
            return -1;
        }
        if (key == MILECTOR_KEY_LEFT)
        {
            if (cursor > 0)
            {
                cursor--;
            }
        }
        else if (key == MILECTOR_KEY_RIGHT)
        {
            if (cursor < length)
            {
                cursor++;
            }
        }
        else if (key == MILECTOR_KEY_HOME)
        {
            cursor = 0;
        }
        else if (key == MILECTOR_KEY_END)
        {
            cursor = length;
        }
        else if (key == MILECTOR_KEY_BACKSPACE)
        {
            if (cursor > 0)
            {
                memmove(buffer + cursor - 1, buffer + cursor,
                        length - cursor + 1);
                cursor--;
                length--;
            }
        }
        else if (key == MILECTOR_KEY_DELETE)
        {
            if (cursor < length)
            {
                memmove(buffer + cursor, buffer + cursor + 1,
                        length - cursor);
                length--;
            }
        }
        else if (key == MILECTOR_KEY_CHAR && c >= 32 && c < 127 &&
                 length + 1 < size)
        {
            memmove(buffer + cursor + 1, buffer + cursor, length - cursor + 1);
            buffer[cursor] = (char)c;
            cursor++;
            length++;
        }
    }
}

static int read_line(const char *prompt, char *buffer, size_t size)
{
    return edit_line(prompt, buffer, size, 1);
}

static int read_line_prefill(const char *prompt, char *buffer, size_t size)
{
    return edit_line(prompt, buffer, size, 0);
}

static long long read_int(const char *prompt, long long fallback)
{
    char buffer[32];
    if (read_line(prompt, buffer, sizeof buffer) != 0 || buffer[0] == '\0')
    {
        return fallback;
    }
    char *end = NULL;
    long long value = strtoll(buffer, &end, 10);
    if (end == buffer || (end != NULL && *end != '\0'))
    {
        return fallback;
    }
    return value;
}

static int confirm(const char *prompt, int default_yes)
{
    char buffer[8];
    if (read_line(prompt, buffer, sizeof buffer) != 0)
    {
        return 0;
    }
    if (buffer[0] == '\0')
    {
        return default_yes;
    }
    return buffer[0] == 's' || buffer[0] == 'S' || buffer[0] == 'y' ||
           buffer[0] == 'Y';
}

static void wait_enter(void)
{
    char buffer[4];
    read_line("Pulse Enter para continuar...", buffer, sizeof buffer);
}

/* ---------------------------------------------------------------- */
/* Selector de coleccion                                            */
/* ---------------------------------------------------------------- */

static void choose_collection(milector_library *library, tui_state *state)
{
    collection_list list;
    memset(&list, 0, sizeof list);
    milector_library_collection_list(library, collection_append, &list);

    printf("  Colecciones Disponibles:\n");
    printf("    0) todas\n");
    for (size_t i = 0; i < list.count; ++i)
    {
        printf("    %zu) %s\n", i + 1, list.items[i].name);
    }

    long long pick = read_int("Coleccion (numero): ", 0);
    if (pick <= 0 || pick > (long long)list.count)
    {
        state->collection_id = 0;
        snprintf(state->collection_name, sizeof state->collection_name,
                 "todas");
    }
    else
    {
        const milector_collection *collection = &list.items[pick - 1];
        state->collection_id = collection->id;
        snprintf(state->collection_name, sizeof state->collection_name, "%s",
                 collection->name);
    }
    collection_list_free(&list);
}

/* ---------------------------------------------------------------- */
/* Pantalla de biblioteca                                           */
/* ---------------------------------------------------------------- */

static void open_book(milector_library *library, const milector_book *book)
{
    milector_pager_options opts;
    memset(&opts, 0, sizeof opts);
    milector_pager_run(library, book, &opts);
}

static void library_screen(milector_library *library, tui_state *state)
{
    for (;;)
    {
        book_list list;
        memset(&list, 0, sizeof list);
        reload(library, state, &list);

        milector_terminal_clear();
        printf("\n=== Biblioteca ===\n");
        printf("Estado: %s | Favoritos: %s | Orden: %s%s | Coleccion: %s"
               " | busqueda: %s\n",
               status_label(state->status_cycle),
               state->favorite_only ? "solo" : "todos",
               sort_name(state->sort_cycle),
               state->descending ? " desc" : " asc", state->collection_name,
               state->search[0] != '\0' ? state->search : "(todas)");

        if (list.count == 0)
        {
            printf("  (sin documentos)\n");
        }
        for (size_t i = 0; i < list.count; ++i)
        {
            const milector_book *book = &list.items[i];
            printf("  %4lld) %-36.36s %-16.16s [%-5s] %-10s %s\n", book->code,
                   book->title[0] != '\0' ? book->title : "(Sin Titulo)",
                   book->author[0] != '\0' ? book->author : "(Sin Autor)",
                   book->format,
                   milector_book_status_to_string(book->status),
                   book->is_favorite ? "*" : "");
        }

        printf("  Acciones:\n");
        printf("  1) Leer un Libro\n");
        printf("  2) Buscar\n");
        printf("  3) Cambiar Estado\n");
        printf("  4) Cambiar Orden\n");
        printf("  5) Invertir Orden\n");
        printf("  6) Alternar Solo Favoritos\n");
        printf("  7) Cambiar Coleccion\n");
        printf("  0) Volver\n");

        long long choice = read_int("Opcion: ", 0);
        if (choice == 0)
        {
            list_free(&list);
            break;
        }
        if (choice == 1)
        {
            long long id = read_int("ID del libro: ", 0);
            milector_book book;
            if (id >= 1 &&
                    milector_library_get_by_code(library, id, &book) ==
                    MILECTOR_OK)
            {
                open_book(library, &book);
            }
            else
            {
                printf("ID no valido.\n");
            }
        }
        else if (choice == 2)
        {
            char buffer[TUI_SEARCH_MAX];
            if (read_line("Buscar: ", buffer, sizeof buffer) == 0)
            {
                snprintf(state->search, sizeof state->search, "%s", buffer);
            }
        }
        else if (choice == 3)
        {
            state->status_cycle = (state->status_cycle + 1) % 4;
        }
        else if (choice == 4)
        {
            state->sort_cycle = (state->sort_cycle + 1) % 5;
        }
        else if (choice == 5)
        {
            state->descending = !state->descending;
        }
        else if (choice == 6)
        {
            state->favorite_only = !state->favorite_only;
        }
        else if (choice == 7)
        {
            choose_collection(library, state);
        }
        else
        {
            printf("Opcion no valida.\n");
        }
        list_free(&list);
    }
}

/* ---------------------------------------------------------------- */
/* Pantalla de colecciones                                          */
/* ---------------------------------------------------------------- */

static void open_collection(milector_library *library,
                            const milector_collection *collection)
{
    tui_state state;
    state_init(&state);
    state.collection_id = collection->id;
    snprintf(state.collection_name, sizeof state.collection_name, "%s",
             collection->name);
    library_screen(library, &state);
}

static void collections_screen(milector_library *library)
{
    for (;;)
    {
        collection_list list;
        memset(&list, 0, sizeof list);
        milector_library_collection_list(library, collection_append, &list);

        milector_terminal_clear();
        printf("\n=== Colecciones (%zu) ===\n", list.count);
        if (list.count == 0)
        {
            printf("  (sin colecciones)\n");
        }
        for (size_t i = 0; i < list.count; ++i)
        {
            printf("  %3zu) %-30.30s %s\n", i + 1, list.items[i].name,
                   list.items[i].description);
        }

        long long base = (long long)list.count;
        printf("  %lld) Nueva Coleccion\n", base + 1);
        printf("  %lld) Abrir Coleccion\n", base + 2);
        printf("  %lld) Eliminar Coleccion\n", base + 3);
        printf("  0) Volver\n");

        long long choice = read_int("Opcion: ", 0);
        if (choice == 0)
        {
            collection_list_free(&list);
            break;
        }
        if (choice >= 1 && choice <= base)
        {
            open_collection(library, &list.items[choice - 1]);
        }
        else if (choice == base + 1)
        {
            char name[MILECTOR_COLLECTION_NAME_MAX];
            if (read_line("Nombre de la coleccion: ", name, sizeof name) == 0 &&
                    name[0] != '\0')
            {
                long long id = 0;
                milector_error err = milector_library_collection_create(
                                         library, name, NULL, &id);
                if (err == MILECTOR_ERR_ALREADY_EXISTS)
                {
                    printf("Ya existe una coleccion con ese nombre.\n");
                }
                else if (err != MILECTOR_OK)
                {
                    printf("Error: %s\n", milector_error_message(err));
                }
                else
                {
                    printf("Coleccion \"%s\" creada (id %lld).\n", name, id);
                }
            }
        }
        else if (choice == base + 2)
        {
            long long n = read_int("Numero de coleccion a abrir: ", 0);
            if (n >= 1 && n <= base)
            {
                open_collection(library, &list.items[n - 1]);
            }
            else
            {
                printf("Numero no valido.\n");
            }
        }
        else if (choice == base + 3)
        {
            long long n = read_int("Numero de coleccion a eliminar: ", 0);
            if (n >= 1 && n <= base)
            {
                milector_error err = milector_library_collection_delete(
                                         library, list.items[n - 1].id);
                if (err != MILECTOR_OK)
                {
                    printf("Error: %s\n", milector_error_message(err));
                }
                else
                {
                    printf("Coleccion \"%s\" eliminada.\n",
                           list.items[n - 1].name);
                }
            }
            else
            {
                printf("Numero no valido.\n");
            }
        }
        else
        {
            printf("Opcion no valida.\n");
        }
        collection_list_free(&list);
    }
}

/* ---------------------------------------------------------------- */
/* Importacion                                                      */
/* ---------------------------------------------------------------- */

typedef struct path_list
{
    char *items; /* count rutas de MILECTOR_PATH_MAX bytes cada una */
    size_t count;
    size_t capacity;
} path_list;

static int path_list_add(path_list *list, const char *path)
{
    if (list->count == list->capacity)
    {
        size_t next = list->capacity == 0 ? 32 : list->capacity * 2;
        char *grown = realloc(list->items, next * MILECTOR_PATH_MAX);
        if (grown == NULL)
        {
            return -1;
        }
        list->items = grown;
        list->capacity = next;
    }
    size_t len = strlen(path);
    if (len >= MILECTOR_PATH_MAX)
    {
        len = MILECTOR_PATH_MAX - 1;
    }
    memcpy(list->items + list->count * MILECTOR_PATH_MAX, path, len);
    list->items[list->count * MILECTOR_PATH_MAX + len] = '\0';
    list->count++;
    return 0;
}

static void path_list_free(path_list *list)
{
    free(list->items);
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

static const char *path_name(const char *path)
{
    const char *name = path;
    for (const char *p = path; *p != '\0'; ++p)
    {
        if (*p == '/' || *p == '\\')
        {
            name = p + 1;
        }
    }
    return name;
}

static int file_is_compatible(const char *path)
{
    FILE *file = fopen(path, "rb");
    if (file == NULL)
    {
        return 0;
    }
    unsigned char header[4096];
    size_t n = fread(header, 1, sizeof header, file);
    fclose(file);
    const char *format = milector_detect_format(path, header, n);
    return milector_format_is_supported(format);
}

typedef struct collect_ctx
{
    const char *dir;
    path_list *list;
} collect_ctx;

static int collect_file(const char *name, int is_dir, void *user_data)
{
    collect_ctx *ctx = user_data;
    if (is_dir || name[0] == '.')
    {
        return 0;
    }
    char full[MILECTOR_PATH_MAX];
    if (milector_path_join(full, sizeof full, ctx->dir, name) != MILECTOR_OK)
    {
        return 0;
    }
    if (file_is_compatible(full))
    {
        path_list_add(ctx->list, full);
    }
    return 0;
}

static void collect_compatible_files(const char *dir, path_list *list)
{
    collect_ctx ctx;
    ctx.dir = dir;
    ctx.list = list;
    milector_platform_list_dir(dir, collect_file, &ctx);
}

/*
 * Interpreta una seleccion como "1,3 5-7" o "a". Marca en marks (de count
 * elementos) los indices elegidos y devuelve cuantos son.
 */
static int parse_selection(const char *text, int count, int *marks)
{
    int selected = 0;
    if (text[0] == 'a' || text[0] == 'A' || text[0] == '*')
    {
        for (int i = 0; i < count; ++i)
        {
            if (!marks[i])
            {
                marks[i] = 1;
                selected++;
            }
        }
        return selected;
    }

    const char *p = text;
    while (*p != '\0')
    {
        while (*p == ' ' || *p == ',' || *p == ';' || *p == '\t')
        {
            p++;
        }
        if (*p == '\0')
        {
            break;
        }
        if (!isdigit((unsigned char)*p))
        {
            while (*p != '\0' && *p != ' ' && *p != ',' && *p != ';')
            {
                p++;
            }
            continue;
        }

        char *end = NULL;
        long from = strtol(p, &end, 10);
        p = end;
        long to = from;
        if (*p == '-')
        {
            p++;
            if (isdigit((unsigned char)*p))
            {
                to = strtol(p, &end, 10);
                p = end;
            }
        }
        for (long i = from; i <= to; ++i)
        {
            if (i >= 1 && i <= count && !marks[i - 1])
            {
                marks[i - 1] = 1;
                selected++;
            }
        }
    }
    return selected;
}

static void tui_import_one(milector_library *library, const char *path,
                           int ask_duplicates, milector_import_stats *stats)
{
    milector_book book;
    milector_error err = milector_library_import(library, path, &book);
    if (err == MILECTOR_OK)
    {
        stats->imported++;
        printf("  Importado: %s [%s]\n", book.title, book.format);
        return;
    }
    if (err == MILECTOR_ERR_ALREADY_EXISTS)
    {
        int force = 0;
        if (ask_duplicates)
        {
            char prompt[640];
            snprintf(prompt, sizeof prompt,
                     "  Ya existe \"%s\". Importar otra copia? [s/N] ",
                     book.title);
            force = confirm(prompt, 0);
        }
        if (force)
        {
            milector_book copy;
            milector_error fe = milector_library_import_ex(library, path, 1,
                                &copy);
            if (fe == MILECTOR_OK)
            {
                stats->imported++;
                printf("  Copia importada: %s [%s]\n", copy.title,
                       copy.format);
            }
            else
            {
                stats->failed++;
                printf("  Error al importar copia: %s\n",
                       milector_error_message(fe));
            }
        }
        else
        {
            stats->duplicates++;
            printf("  Duplicado: %s (omitido)\n", book.title);
        }
        return;
    }
    stats->failed++;
    printf("  Error: %s (%s)\n", milector_error_message(err), path_name(path));
}

static void print_import_summary(const milector_import_stats *stats)
{
    printf("Resumen: %lld importado(s), %lld duplicado(s), %lld error(es).\n",
           stats->imported, stats->duplicates, stats->failed);
}

static void import_screen(milector_library *library)
{
    char path[MILECTOR_PATH_MAX];
    char inbox[MILECTOR_PATH_MAX];
    if (milector_paths_inbox_dir(inbox, sizeof inbox) == MILECTOR_OK)
    {
        snprintf(path, sizeof path, "%s", inbox);
    }
    else
    {
        path[0] = '\0';
    }

    if (read_line_prefill("Ruta (archivo o carpeta): ", path, sizeof path) != 0 ||
            path[0] == '\0')
    {
        return;
    }

    milector_import_stats stats;
    memset(&stats, 0, sizeof stats);

    if (milector_platform_is_regular_file(path))
    {
        int ask = confirm("Preguntar antes de importar duplicados? [S/n] ", 1);
        printf("Importando...\n");
        tui_import_one(library, path, ask, &stats);
        print_import_summary(&stats);
        wait_enter();
        return;
    }

    if (!milector_platform_is_dir(path))
    {
        printf("No existe o no es accesible: %s\n", path);
        wait_enter();
        return;
    }

    path_list files;
    memset(&files, 0, sizeof files);
    collect_compatible_files(path, &files);
    if (files.count == 0)
    {
        printf("No se encontraron documentos compatibles en:\n  %s\n", path);
        path_list_free(&files);
        wait_enter();
        return;
    }

    printf("Documentos compatibles en %s:\n", path);
    for (size_t i = 0; i < files.count; ++i)
    {
        printf("  %3zu) %s\n", i + 1,
               path_name(files.items + i * MILECTOR_PATH_MAX));
    }
    printf("Selecciona archivos (ej: 1,3 5-7 | a=todos | 0=cancelar)\n");

    char selection[256];
    if (read_line("Seleccion: ", selection, sizeof selection) != 0 ||
            selection[0] == '0')
    {
        path_list_free(&files);
        return;
    }

    int *marks = calloc(files.count, sizeof *marks);
    if (marks == NULL)
    {
        path_list_free(&files);
        return;
    }
    int chosen = parse_selection(selection, (int)files.count, marks);
    if (chosen == 0)
    {
        printf("Seleccion no valida.\n");
        free(marks);
        path_list_free(&files);
        wait_enter();
        return;
    }

    int ask = confirm("Preguntar antes de importar duplicados? [S/n] ", 1);
    printf("Importando %d documento(s)...\n", chosen);
    for (size_t i = 0; i < files.count; ++i)
    {
        if (marks[i])
        {
            tui_import_one(library, files.items + i * MILECTOR_PATH_MAX, ask,
                           &stats);
        }
    }
    print_import_summary(&stats);
    free(marks);
    path_list_free(&files);
    wait_enter();
}

/* ---------------------------------------------------------------- */
/* Estadisticas                                                     */
/* ---------------------------------------------------------------- */

static void tally_book(const milector_book *book, void *user_data)
{
    library_stats *stats = user_data;
    stats->total++;
    if (book->status == MILECTOR_STATUS_UNREAD)
    {
        stats->unread++;
    }
    else if (book->status == MILECTOR_STATUS_READING)
    {
        stats->reading++;
    }
    else
    {
        stats->finished++;
    }
    if (book->is_favorite)
    {
        stats->favorites++;
    }

    for (size_t i = 0; i < stats->format_count; ++i)
    {
        if (strcmp(stats->formats[i].name, book->format) == 0)
        {
            stats->formats[i].count++;
            return;
        }
    }
    if (stats->format_count < TUI_MAX_FORMATS)
    {
        format_tally *tally = &stats->formats[stats->format_count++];
        snprintf(tally->name, sizeof tally->name, "%s", book->format);
        tally->count = 1;
    }
}

static void stats_screen(milector_library *library)
{
    library_stats stats;
    memset(&stats, 0, sizeof stats);
    milector_library_query(library, NULL, tally_book, &stats);

    printf("\n=== Estadisticas de la biblioteca ===\n");
    printf("  Documentos:  %lld\n", stats.total);
    printf("  Pendientes:  %lld\n", stats.unread);
    printf("  En curso:    %lld\n", stats.reading);
    printf("  Terminados:  %lld\n", stats.finished);
    printf("  Favoritos:   %lld\n", stats.favorites);
    printf("  Por formato:\n");
    if (stats.format_count == 0)
    {
        printf("    (sin documentos)\n");
    }
    for (size_t i = 0; i < stats.format_count; ++i)
    {
        printf("    %-10s %lld\n", stats.formats[i].name,
               stats.formats[i].count);
    }
}

/* ---------------------------------------------------------------- */
/* Menu principal                                                   */
/* ---------------------------------------------------------------- */

typedef enum menu_action
{
    MENU_NONE = 0,
    MENU_LIBRARY,
    MENU_SEARCH,
    MENU_COLLECTIONS,
    MENU_IMPORT,
    MENU_STATS,
    MENU_QUIT
} menu_action;

static menu_action main_menu(void)
{
    printf("\n\x1b[1mMiLectorC\x1b[0m - Menu principal\n");
    printf("  1) Biblioteca\n");
    printf("  2) Buscar\n");
    printf("  3) Colecciones\n");
    printf("  4) Importar documento o carpeta\n");
    printf("  5) Estadisticas\n");
    printf("  0) Salir\n");

    long long choice = read_int("Opcion: ", 0);
    switch (choice)
    {
    case 1:
        return MENU_LIBRARY;
    case 2:
        return MENU_SEARCH;
    case 3:
        return MENU_COLLECTIONS;
    case 4:
        return MENU_IMPORT;
    case 5:
        return MENU_STATS;
    case 0:
        return MENU_QUIT;
    default:
        printf("Opcion no valida.\n");
        return MENU_NONE;
    }
}

milector_error milector_tui_run(milector_library *library)
{
    if (library == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }

    milector_terminal_init();

    int running = 1;
    while (running)
    {
        milector_terminal_clear();
        menu_action action = main_menu();
        switch (action)
        {
        case MENU_LIBRARY:
        {
            tui_state state;
            state_init(&state);
            library_screen(library, &state);
            break;
        }
        case MENU_SEARCH:
        {
            char query[TUI_SEARCH_MAX];
            if (read_line("Buscar: ", query, sizeof query) == 0 &&
                    query[0] != '\0')
            {
                tui_state state;
                state_init(&state);
                snprintf(state.search, sizeof state.search, "%s", query);
                library_screen(library, &state);
            }
            break;
        }
        case MENU_COLLECTIONS:
            collections_screen(library);
            break;
        case MENU_IMPORT:
            import_screen(library);
            break;
        case MENU_STATS:
            stats_screen(library);
            wait_enter();
            break;
        case MENU_QUIT:
            running = 0;
            break;
        default:
            break;
        }
    }

    milector_terminal_shutdown();
    return MILECTOR_OK;
}
