#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/error.h"
#include "milector/library.h"
#include "milector/pager.h"
#include "milector/terminal.h"
#include "milector/tui.h"

#define MILECTOR_VERSION "0.4.0"

static void print_usage(void)
{
    printf("MiLectorC %s - lector de libros y documentos offline\n\n",
           MILECTOR_VERSION);
    printf("Uso:\n");
    printf("  milector <comando> [argumentos]\n\n");
    printf("Comandos:\n");
    printf("  init                       Inicializa estructura y base de datos.\n");
    printf("  status                     Muestra el estado de la biblioteca.\n");
    printf("  list [opciones]            Lista documentos.\n");
    printf("  search <texto> [opciones]  Busca por titulo, autor o archivo.\n");
    printf("  import <archivo|carpeta>... Importa documentos o carpetas (-r, -y, -f).\n");
    printf("  remove <n>                 Elimina un documento.\n");
    printf("  read <n> [opciones]        Lee con paginacion adaptativa.\n");
    printf("  favorite <n>               Marca como favorito.\n");
    printf("  unfavorite <n>             Quita de favoritos.\n");
    printf("  collections                Lista colecciones.\n");
    printf("  collection-new <nombre>    Crea una coleccion.\n");
    printf("  collection-rm <id>         Elimina una coleccion.\n");
    printf("  collection-add <cid> <n>   Anade un libro a una coleccion.\n");
    printf("  collection-remove <cid> <n> Quita un libro de una coleccion.\n");
    printf("  collection <id>            Lista los libros de una coleccion.\n");
    printf("  backup [archivo]           Copia de seguridad de la base de datos.\n");
    printf("  restore <archivo>          Restaura la base desde una copia.\n");
    printf("  clear                      Limpia la pantalla de la consola.\n");
    printf("  show <n>                   Muestra la ficha de un documento.\n");
    printf("  bookmark-add <n> [nombre]  Crea un marcador en la posicion actual.\n");
    printf("  bookmarks <n>              Lista los marcadores de un documento.\n");
    printf("  bookmark-rm <bid>          Elimina un marcador.\n");
    printf("  note-add <n> <texto>       Anade una nota en la posicion actual.\n");
    printf("  notes <n>                  Lista las notas de un documento.\n");
    printf("  note-rm <nid>              Elimina una nota.\n");
    printf("  sessions <n>               Muestra las sesiones de lectura.\n");
    printf("  menu                       Abre el menu interactivo (TUI).\n");
    printf("  tui                        Alias de menu.\n");
    printf("  version                    Muestra la version.\n");
    printf("  help                       Muestra esta ayuda.\n\n");
    printf("Opciones de list/search:\n");
    printf("  --sort Titulo|Autor|Importado|Abierto|status  --desc\n");
    printf("  --status Sin Leer|Leyendo|Terminado  --format FORMAT\n");
    printf("  --favorite  --collection ID\n\n");
    printf("Opciones de read: --once --offset N --width N --height N\n");
}

static void print_paths(const milector_paths *paths)
{
    printf("  Datos:         %s\n", paths->data_dir);
    printf("  Configuracion: %s\n", paths->config_dir);
    printf("  Base de datos: %s\n", paths->db_path);
    printf("  Documentos:    %s\n", paths->books_dir);
}

static int report_error(milector_error err, const char *context)
{
    fprintf(stderr, "Error: %s (%s)\n", milector_error_message(err), context);
    return 1;
}

static void print_book(const milector_book *book, void *user_data)
{
    long long *total = user_data;
    *total += 1;
    const char *author = book->author[0] != '\0' ? book->author : "(sin autor)";
    printf("%4lld. %-38.38s %-18.18s [%-5s] %-8s %s\n", book->code,
           book->title, author, book->format,
           milector_book_status_to_string(book->status),
           book->is_favorite ? "*" : " ");
}

static void print_collection(const milector_collection *collection,
                             void *user_data)
{
    long long *total = user_data;
    *total += 1;
    printf("%4lld. %-30.30s %s\n", collection->id, collection->name,
           collection->description);
}

static int open_library(milector_library *library)
{
    milector_error err = milector_library_open(library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo abrir la biblioteca");
    }
    return 0;
}

/* Resuelve un identificador visible (code) al documento correspondiente. */
static milector_error library_book_by_code(milector_library *library,
        const char *arg,
        milector_book *out_book)
{
    if (arg == NULL)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    char *end = NULL;
    long long code = strtoll(arg, &end, 10);
    if (end == arg || (end != NULL && *end != '\0') || code < 1)
    {
        return MILECTOR_ERR_INVALID_ARGUMENT;
    }
    return milector_library_get_by_code(library, code, out_book);
}

static int cmd_init(void)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    printf("Biblioteca inicializada en:\n");
    print_paths(&library.paths);
    char inbox[MILECTOR_PATH_MAX];
    if (milector_paths_inbox_dir(inbox, sizeof inbox) == MILECTOR_OK)
    {
        printf("  Carpeta de entrada: %s\n", inbox);
    }
    printf("Version de esquema: %d\n", milector_db_schema_version(&library.db));

    milector_library_close(&library);
    return 0;
}

static int cmd_status(void)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long total = 0;
    milector_error err = milector_library_count(&library, &total);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se pudo consultar la biblioteca");
    }

    printf("Estado de MiLectorC %s\n", MILECTOR_VERSION);
    print_paths(&library.paths);
    char inbox[MILECTOR_PATH_MAX];
    if (milector_paths_inbox_dir(inbox, sizeof inbox) == MILECTOR_OK)
    {
        printf("  Carpeta de entrada: %s\n", inbox);
    }
    printf("Version de esquema: %d\n", milector_db_schema_version(&library.db));
    printf("Documentos: %lld\n", total);
    milector_library_close(&library);
    return 0;
}

static milector_sort_field sort_from_string(const char *name)
{
    if (strcmp(name, "author") == 0)
    {
        return MILECTOR_SORT_AUTHOR;
    }
    if (strcmp(name, "imported") == 0)
    {
        return MILECTOR_SORT_IMPORTED;
    }
    if (strcmp(name, "opened") == 0)
    {
        return MILECTOR_SORT_LAST_OPENED;
    }
    if (strcmp(name, "status") == 0)
    {
        return MILECTOR_SORT_STATUS;
    }
    return MILECTOR_SORT_TITLE;
}

static int parse_query_options(int start, int argc, char **argv,
                               milector_book_query *query)
{
    for (int i = start; i < argc; ++i)
    {
        if (strcmp(argv[i], "--sort") == 0 && i + 1 < argc)
        {
            query->sort = sort_from_string(argv[++i]);
        }
        else if (strcmp(argv[i], "--desc") == 0)
        {
            query->descending = 1;
        }
        else if (strcmp(argv[i], "--status") == 0 && i + 1 < argc)
        {
            query->status = argv[++i];
        }
        else if (strcmp(argv[i], "--format") == 0 && i + 1 < argc)
        {
            query->format = argv[++i];
        }
        else if (strcmp(argv[i], "--favorite") == 0)
        {
            query->favorite_only = 1;
        }
        else if (strcmp(argv[i], "--collection") == 0 && i + 1 < argc)
        {
            query->collection_id = strtoll(argv[++i], NULL, 10);
        }
        else
        {
            fprintf(stderr, "Opcion desconocida: %s\n", argv[i]);
            return -1;
        }
    }
    return 0;
}

static int cmd_list(int argc, char **argv)
{
    milector_book_query query;
    memset(&query, 0, sizeof query);
    query.sort = MILECTOR_SORT_STATUS_GROUP;
    if (parse_query_options(1, argc, argv, &query) != 0)
    {
        return 2;
    }

    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long total = 0;
    milector_error err = milector_library_query(&library, &query, print_book,
                         &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo listar la biblioteca");
    }

    if (total == 0)
    {
        printf("Sin documentos que mostrar.\n");
    }
    else
    {
        printf("Documentos: %lld\n", total);
    }
    return 0;
}

static int cmd_search(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr, "Uso: milector search <texto> [opciones]\n");
        return 2;
    }

    milector_book_query query;
    memset(&query, 0, sizeof query);
    query.sort = MILECTOR_SORT_STATUS_GROUP;
    query.text = argv[1];
    if (parse_query_options(2, argc, argv, &query) != 0)
    {
        return 2;
    }

    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long total = 0;
    milector_error err = milector_library_query(&library, &query, print_book,
                         &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo buscar en la biblioteca");
    }

    if (total == 0)
    {
        printf("Sin resultados para \"%s\".\n", argv[1]);
    }
    else
    {
        printf("Resultados: %lld\n", total);
    }
    return 0;
}

typedef struct cli_import_ctx
{
    milector_library *library;
    int force_all;   /* importa todos los duplicados sin preguntar */
    int assume_yes;  /* no pregunta: omite los duplicados */
    int interactive; /* hay terminal interactiva */
    long long forced; /* duplicados importados como copia nueva */
} cli_import_ctx;

static int ask_yes_no(const char *prompt)
{
    char buffer[16];
    printf("%s", prompt);
    fflush(stdout);
    if (fgets(buffer, sizeof buffer, stdin) == NULL)
    {
        return 0;
    }
    return buffer[0] == 's' || buffer[0] == 'S' || buffer[0] == 'y' ||
           buffer[0] == 'Y';
}

static void report_import(const char *source_path, const milector_book *book,
                          milector_error result, void *user_data)
{
    cli_import_ctx *ctx = user_data;

    if (result == MILECTOR_OK && book != NULL)
    {
        printf("Importado: %s [%s] -> %s (id %lld)\n", book->title,
               book->format, book->relative_path, book->code);
        return;
    }
    if (result == MILECTOR_ERR_ALREADY_EXISTS && book != NULL)
    {
        int force = ctx != NULL && ctx->force_all;
        if (!force && ctx != NULL && ctx->interactive && !ctx->assume_yes)
        {
            char prompt[640];
            snprintf(prompt, sizeof prompt,
                     "Ya existe \"%s\". Importar otra copia? [s/N] ",
                     book->title);
            force = ask_yes_no(prompt);
        }
        if (force && ctx != NULL)
        {
            milector_book copy;
            milector_error err = milector_library_import_ex(
                                     ctx->library, source_path, 1, &copy);
            if (err == MILECTOR_OK)
            {
                ctx->forced++;
                printf("Copia importada: %s [%s] (id %lld)\n", copy.title,
                       copy.format, copy.code);
            }
            else
            {
                fprintf(stderr, "Error al importar copia de \"%s\": %s\n",
                        source_path, milector_error_message(err));
            }
        }
        else
        {
            printf("Duplicado: %s ya existe (id %lld). Se omitio.\n",
                   book->title, book->code);
        }
        return;
    }
    fprintf(stderr, "Error al importar \"%s\": %s\n", source_path,
            milector_error_message(result));
}

static int cmd_import(int count, char **args)
{
    int recursive = 0;
    int force_all = 0;
    int assume_yes = 0;
    const char **sources = malloc((size_t)count * sizeof *sources);
    if (sources == NULL)
    {
        fprintf(stderr, "Error: sin memoria.\n");
        return 1;
    }

    int source_count = 0;
    for (int i = 0; i < count; ++i)
    {
        if (strcmp(args[i], "--recursive") == 0 || strcmp(args[i], "-r") == 0)
        {
            recursive = 1;
        }
        else if (strcmp(args[i], "--yes") == 0 || strcmp(args[i], "-y") == 0)
        {
            assume_yes = 1;
        }
        else if (strcmp(args[i], "--force") == 0 || strcmp(args[i], "-f") == 0)
        {
            force_all = 1;
        }
        else if (args[i][0] == '-' && args[i][1] != '\0')
        {
            fprintf(stderr, "Opcion desconocida: %s\n", args[i]);
            free(sources);
            return 2;
        }
        else
        {
            sources[source_count++] = args[i];
        }
    }

    if (source_count == 0)
    {
        fprintf(stderr,
                "Uso: milector import <archivo|carpeta>... [-r] [-y] [-f]\n");
        free(sources);
        return 2;
    }

    milector_library library;
    if (open_library(&library) != 0)
    {
        free(sources);
        return 1;
    }

    cli_import_ctx ctx;
    memset(&ctx, 0, sizeof ctx);
    ctx.library = &library;
    ctx.force_all = force_all;
    ctx.assume_yes = assume_yes;
    ctx.interactive = milector_terminal_is_interactive();

    milector_import_stats total;
    memset(&total, 0, sizeof total);

    for (int i = 0; i < source_count; ++i)
    {
        milector_import_stats stats;
        memset(&stats, 0, sizeof stats);
        milector_error err = milector_library_import_tree(
                                 &library, sources[i], recursive, report_import, &ctx, &stats);
        if (err == MILECTOR_ERR_NOT_FOUND)
        {
            fprintf(stderr, "No existe o no es accesible: %s\n", sources[i]);
            total.failed++;
            continue;
        }
        if (err != MILECTOR_OK)
        {
            fprintf(stderr, "Error al importar \"%s\": %s\n", sources[i],
                    milector_error_message(err));
            total.failed++;
            continue;
        }
        total.imported += stats.imported + ctx.forced;
        total.duplicates += stats.duplicates - ctx.forced;
        total.failed += stats.failed;
        total.skipped += stats.skipped;
        ctx.forced = 0;
    }

    milector_library_close(&library);
    free(sources);

    printf("Resumen: %lld importado(s), %lld duplicado(s), %lld error(es)",
           total.imported, total.duplicates, total.failed);
    if (total.skipped > 0)
    {
        printf(", %lld omitido(s)", total.skipped);
    }
    printf(".\n");

    return total.failed > 0 ? 1 : 0;
}

static int cmd_remove(const char *code_arg)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_book book;
    milector_error err = library_book_by_code(&library, code_arg, &book);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se encontro el documento");
    }

    err = milector_library_remove(&library, book.id);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo eliminar el documento");
    }

    printf("Documento %lld eliminado de la biblioteca.\n", book.code);
    return 0;
}

static int cmd_read(int argc, char **argv)
{
    if (argc < 2)
    {
        fprintf(stderr,
                "Uso: milector read <id> [--once] [--offset N]"
                " [--width N] [--height N]\n");
        return 2;
    }

    milector_pager_options options;
    memset(&options, 0, sizeof options);

    for (int i = 2; i < argc; ++i)
    {
        if (strcmp(argv[i], "--once") == 0)
        {
            options.once = 1;
        }
        else if (strcmp(argv[i], "--offset") == 0 && i + 1 < argc)
        {
            options.has_start = 1;
            options.start_offset = strtoll(argv[++i], NULL, 10);
        }
        else if (strcmp(argv[i], "--width") == 0 && i + 1 < argc)
        {
            options.width = atoi(argv[++i]);
        }
        else if (strcmp(argv[i], "--height") == 0 && i + 1 < argc)
        {
            options.height = atoi(argv[++i]);
        }
        else
        {
            fprintf(stderr, "Opcion desconocida: %s\n", argv[i]);
            return 2;
        }
    }

    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_book book;
    milector_error err = library_book_by_code(&library, argv[1], &book);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se encontro el documento");
    }

    err = milector_pager_run(&library, &book, &options);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo leer el documento");
    }
    return 0;
}

static int cmd_set_favorite(const char *code_arg, int favorite)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_book book;
    milector_error err = library_book_by_code(&library, code_arg, &book);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se encontro el documento");
    }

    err = milector_library_set_favorite(&library, book.id, favorite);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo actualizar el favorito");
    }

    printf("Documento %lld %s.\n", book.code,
           favorite ? "marcado como favorito" : "quitado de favoritos");
    return 0;
}

static int cmd_collections(void)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long total = 0;
    milector_error err = milector_library_collection_list(
                             &library, print_collection, &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudieron listar las colecciones");
    }

    if (total == 0)
    {
        printf("No hay colecciones.\n");
    }
    else
    {
        printf("Colecciones: %lld\n", total);
    }
    return 0;
}

static int cmd_collection_new(const char *name, const char *description)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long id = 0;
    milector_error err = milector_library_collection_create(&library, name,
                         description, &id);
    milector_library_close(&library);
    if (err == MILECTOR_ERR_ALREADY_EXISTS)
    {
        fprintf(stderr, "Error: ya existe una coleccion llamada \"%s\".\n",
                name);
        return 1;
    }
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo crear la coleccion");
    }

    printf("Coleccion creada: %s (id %lld)\n", name, id);
    return 0;
}

static int cmd_collection_delete(const char *id)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_error err = milector_library_collection_delete(
                             &library, strtoll(id, NULL, 10));
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo eliminar la coleccion");
    }

    printf("Coleccion %s eliminada.\n", id);
    return 0;
}

static int cmd_collection_add(const char *collection_id, const char *book_code,
                              int add)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_book book;
    milector_error err = library_book_by_code(&library, book_code, &book);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se encontro el documento");
    }

    long long cid = strtoll(collection_id, NULL, 10);
    err = add ? milector_library_collection_add(&library, cid, book.id)
          : milector_library_collection_remove(&library, cid, book.id);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err,
                            add ? "no se pudo anadir el libro"
                            : "no se pudo quitar el libro");
    }

    printf("Libro %lld %s la coleccion %s.\n", book.code,
           add ? "anadido a" : "quitado de", collection_id);
    return 0;
}

static int cmd_collection_show(const char *id)
{
    milector_book_query query;
    memset(&query, 0, sizeof query);
    query.sort = MILECTOR_SORT_STATUS_GROUP;
    query.collection_id = strtoll(id, NULL, 10);

    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    long long total = 0;
    milector_error err = milector_library_query(&library, &query, print_book,
                         &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo listar la coleccion");
    }

    if (total == 0)
    {
        printf("La coleccion esta vacia.\n");
    }
    else
    {
        printf("Documentos: %lld\n", total);
    }
    return 0;
}

static void print_bookmark(const milector_bookmark *bookmark, void *user_data)
{
    long long *total = user_data;
    *total += 1;
    printf("%3lld. %-20.20s %-24s %s\n", bookmark->id, bookmark->location,
           bookmark->label[0] != '\0' ? bookmark->label : "(sin nombre)",
           bookmark->created_at);
}

static void print_annotation(const milector_annotation *annotation,
                             void *user_data)
{
    long long *total = user_data;
    *total += 1;
    printf("%3lld. %-20.20s %s  %s\n", annotation->id, annotation->location,
           annotation->note, annotation->created_at);
}

static void print_session(const milector_reading_session *session,
                          void *user_data)
{
    long long *total = user_data;
    *total += 1;
    printf("%3lld. %s  %lld s\n", session->id, session->started_at,
           session->duration_seconds);
}

static int current_location(milector_library *library, const char *id,
                            char *out, size_t size)
{
    milector_reading_progress progress;
    if (milector_library_progress_load(library, id, &progress) == MILECTOR_OK &&
            progress.found && progress.location[0] != '\0')
    {
        snprintf(out, size, "%s", progress.location);
    }
    else
    {
        snprintf(out, size, "0");
    }
    return 0;
}

static int cmd_show(const char *code_arg)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_book book;
    milector_error err = library_book_by_code(&library, code_arg, &book);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se encontro el documento");
    }

    printf("ID:             %lld\n", book.code);
    printf("Titulo:         %s\n", book.title);
    printf("Autor:          %s\n",
           book.author[0] != '\0' ? book.author : "(sin autor)");
    printf("Formato:        %s\n", book.format);
    printf("Estado:         %s\n", milector_book_status_to_string(book.status));
    printf("Favorito:       %s\n", book.is_favorite ? "si" : "no");
    printf("Tamano:         %lld bytes\n", book.file_size);
    printf("Archivo:        %s\n", book.original_name);
    printf("Ruta:           %s\n", book.relative_path);
    printf("Hash:           %s\n", book.file_hash);

    milector_reading_progress progress;
    if (milector_library_progress_load(&library, book.id, &progress) ==
            MILECTOR_OK && progress.found)
    {
        printf("Progreso:       %.1f%% (%s)\n", progress.ratio * 100.0,
               progress.location);
    }
    else
    {
        printf("Progreso:       sin progreso\n");
    }

    long long seconds = 0;
    if (milector_library_total_reading_seconds(&library, book.id, &seconds) ==
            MILECTOR_OK)
    {
        printf("Tiempo lectura: %lld s\n", seconds);
    }

    milector_library_close(&library);
    return 0;
}

static int cmd_bookmark_add(const char *code_arg, const char *label)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_book book;
    if (library_book_by_code(&library, code_arg, &book) != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(MILECTOR_ERR_NOT_FOUND, "no se encontro el documento");
    }
    char location[MILECTOR_PROGRESS_LOCATION_MAX];
    current_location(&library, book.id, location, sizeof location);
    long long bookmark_id = 0;
    milector_error err = milector_library_add_bookmark(&library, book.id,
                         location, label, &bookmark_id);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo crear el marcador");
    }
    printf("Marcador %lld creado en %s.\n", bookmark_id, location);
    return 0;
}

static int cmd_bookmarks(const char *code_arg)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_book book;
    if (library_book_by_code(&library, code_arg, &book) != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(MILECTOR_ERR_NOT_FOUND, "no se encontro el documento");
    }
    long long total = 0;
    milector_error err = milector_library_list_bookmarks(&library, book.id,
                         print_bookmark, &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudieron listar los marcadores");
    }
    printf("Marcadores: %lld\n", total);
    return 0;
}

static int cmd_bookmark_rm(const char *id)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_error err = milector_library_delete_bookmark(
                             &library, strtoll(id, NULL, 10));
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo eliminar el marcador");
    }
    printf("Marcador %s eliminado.\n", id);
    return 0;
}

static int cmd_note_add(const char *code_arg, const char *text)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_book book;
    if (library_book_by_code(&library, code_arg, &book) != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(MILECTOR_ERR_NOT_FOUND, "no se encontro el documento");
    }
    char location[MILECTOR_PROGRESS_LOCATION_MAX];
    current_location(&library, book.id, location, sizeof location);
    long long note_id = 0;
    milector_error err = milector_library_add_annotation(&library, book.id,
                         location, text, &note_id);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo crear la nota");
    }
    printf("Nota %lld creada en %s.\n", note_id, location);
    return 0;
}

static int cmd_notes(const char *code_arg)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_book book;
    if (library_book_by_code(&library, code_arg, &book) != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(MILECTOR_ERR_NOT_FOUND, "no se encontro el documento");
    }
    long long total = 0;
    milector_error err = milector_library_list_annotations(
                             &library, book.id, print_annotation, &total);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudieron listar las notas");
    }
    printf("Notas: %lld\n", total);
    return 0;
}

static int cmd_note_rm(const char *id)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_error err = milector_library_delete_annotation(
                             &library, strtoll(id, NULL, 10));
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo eliminar la nota");
    }
    printf("Nota %s eliminada.\n", id);
    return 0;
}

static int cmd_sessions(const char *code_arg)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }
    milector_book book;
    if (library_book_by_code(&library, code_arg, &book) != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(MILECTOR_ERR_NOT_FOUND, "no se encontro el documento");
    }
    long long total = 0;
    milector_error err = milector_library_list_sessions(&library, book.id,
                         print_session, &total);
    if (err != MILECTOR_OK)
    {
        milector_library_close(&library);
        return report_error(err, "no se pudieron listar las sesiones");
    }
    long long seconds = 0;
    milector_library_total_reading_seconds(&library, book.id, &seconds);
    milector_library_close(&library);
    printf("Sesiones: %lld  Tiempo total: %lld s\n", total, seconds);
    return 0;
}

static int cmd_clear(void)
{
    if (milector_terminal_is_interactive())
    {
        milector_terminal_init();
        milector_terminal_clear();
        milector_terminal_shutdown();
    }
    return 0;
}

static int cmd_backup(const char *dest)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    char used[MILECTOR_PATH_MAX];
    milector_error err = milector_library_backup(&library, dest, used,
                         sizeof used);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo crear la copia de seguridad");
    }

    printf("Copia de seguridad creada: %s\n", used);
    return 0;
}

static int cmd_restore(const char *src)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_error err = milector_library_restore(&library, src);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo restaurar la copia de seguridad");
    }

    printf("Biblioteca restaurada desde: %s\n", src);
    return 0;
}

static int cmd_tui(void)
{
    milector_library library;
    if (open_library(&library) != 0)
    {
        return 1;
    }

    milector_error err = milector_tui_run(&library);
    milector_library_close(&library);
    if (err != MILECTOR_OK)
    {
        return report_error(err, "no se pudo iniciar la interfaz");
    }
    return 0;
}

int main(int argc, char **argv)
{
    milector_terminal_init();

    if (argc <= 1)
    {
        if (milector_terminal_is_interactive())
        {
            return cmd_tui();
        }
        print_usage();
        return 0;
    }

    const char *command = argv[1];

    if (strcmp(command, "init") == 0)
    {
        return cmd_init();
    }
    if (strcmp(command, "status") == 0)
    {
        return cmd_status();
    }
    if (strcmp(command, "list") == 0)
    {
        return cmd_list(argc - 1, argv + 1);
    }
    if (strcmp(command, "search") == 0)
    {
        return cmd_search(argc - 1, argv + 1);
    }
    if (strcmp(command, "import") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector import <archivo>...\n");
            return 2;
        }
        return cmd_import(argc - 2, argv + 2);
    }
    if (strcmp(command, "remove") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector remove <id>\n");
            return 2;
        }
        return cmd_remove(argv[2]);
    }
    if (strcmp(command, "read") == 0)
    {
        return cmd_read(argc - 1, argv + 1);
    }
    if (strcmp(command, "favorite") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector favorite <id>\n");
            return 2;
        }
        return cmd_set_favorite(argv[2], 1);
    }
    if (strcmp(command, "unfavorite") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector unfavorite <id>\n");
            return 2;
        }
        return cmd_set_favorite(argv[2], 0);
    }
    if (strcmp(command, "collections") == 0)
    {
        return cmd_collections();
    }
    if (strcmp(command, "collection-new") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector collection-new <nombre> [desc]\n");
            return 2;
        }
        return cmd_collection_new(argv[2], argc > 3 ? argv[3] : NULL);
    }
    if (strcmp(command, "collection-rm") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector collection-rm <id>\n");
            return 2;
        }
        return cmd_collection_delete(argv[2]);
    }
    if (strcmp(command, "collection-add") == 0)
    {
        if (argc < 4)
        {
            fprintf(stderr, "Uso: milector collection-add <cid> <bid>\n");
            return 2;
        }
        return cmd_collection_add(argv[2], argv[3], 1);
    }
    if (strcmp(command, "collection-remove") == 0)
    {
        if (argc < 4)
        {
            fprintf(stderr, "Uso: milector collection-remove <cid> <bid>\n");
            return 2;
        }
        return cmd_collection_add(argv[2], argv[3], 0);
    }
    if (strcmp(command, "collection") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector collection <id>\n");
            return 2;
        }
        return cmd_collection_show(argv[2]);
    }
    if (strcmp(command, "show") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector show <id>\n");
            return 2;
        }
        return cmd_show(argv[2]);
    }
    if (strcmp(command, "bookmark-add") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector bookmark-add <id> [nombre]\n");
            return 2;
        }
        return cmd_bookmark_add(argv[2], argc > 3 ? argv[3] : NULL);
    }
    if (strcmp(command, "bookmarks") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector bookmarks <id>\n");
            return 2;
        }
        return cmd_bookmarks(argv[2]);
    }
    if (strcmp(command, "bookmark-rm") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector bookmark-rm <marcador>\n");
            return 2;
        }
        return cmd_bookmark_rm(argv[2]);
    }
    if (strcmp(command, "note-add") == 0)
    {
        if (argc < 4)
        {
            fprintf(stderr, "Uso: milector note-add <id> <texto>\n");
            return 2;
        }
        return cmd_note_add(argv[2], argv[3]);
    }
    if (strcmp(command, "notes") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector notes <id>\n");
            return 2;
        }
        return cmd_notes(argv[2]);
    }
    if (strcmp(command, "note-rm") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector note-rm <nota>\n");
            return 2;
        }
        return cmd_note_rm(argv[2]);
    }
    if (strcmp(command, "sessions") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector sessions <id>\n");
            return 2;
        }
        return cmd_sessions(argv[2]);
    }
    if (strcmp(command, "clear") == 0)
    {
        return cmd_clear();
    }
    if (strcmp(command, "backup") == 0)
    {
        return cmd_backup(argc > 2 ? argv[2] : NULL);
    }
    if (strcmp(command, "restore") == 0)
    {
        if (argc < 3)
        {
            fprintf(stderr, "Uso: milector restore <archivo>\n");
            return 2;
        }
        return cmd_restore(argv[2]);
    }
    if (strcmp(command, "tui") == 0 || strcmp(command, "menu") == 0)
    {
        return cmd_tui();
    }
    if (strcmp(command, "version") == 0 || strcmp(command, "--version") == 0)
    {
        printf("MiLectorC %s\n", MILECTOR_VERSION);
        return 0;
    }
    if (strcmp(command, "help") == 0 || strcmp(command, "--help") == 0 ||
            strcmp(command, "-h") == 0)
    {
        print_usage();
        return 0;
    }

    fprintf(stderr, "Comando desconocido: %s\n\n", command);
    print_usage();
    return 2;
}
