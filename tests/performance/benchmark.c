/*
 * Prueba de rendimiento y consumo de recursos de MiLectorC.
 *
 * Mide el tiempo de insercion y consulta de una biblioteca con muchos
 * registros, la busqueda por texto y el recorrido completo de un documento
 * grande con la paginacion adaptativa. No impone umbrales rigidos: sirve
 * como medicion reproducible para la seccion 10 del SDD.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "milector/database.h"
#include "milector/library.h"
#include "milector/paths.h"
#include "milector/reader.h"
#include "milector/text_layout.h"

#define BENCH_BOOKS 100
#define BENCH_LINES 8000

static int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "FALLO %s:%d -> %s\n", __FILE__, __LINE__,        \
                    #condition);                                               \
            failures++;                                                        \
        }                                                                      \
    } while (0)

static double now_ms(void)
{
    return (double)clock() * 1000.0 / (double)CLOCKS_PER_SEC;
}

static int write_repeated(const char *path, int lines)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL)
    {
        return -1;
    }
    for (int i = 0; i < lines; ++i)
    {
        if (fprintf(file,
                    "Linea %06d de un documento grande con texto suficiente "
                    "para medir la paginacion y el ajuste de palabras al ancho "
                    "de la terminal disponible.\n", i) < 0)
        {
            fclose(file);
            return -1;
        }
    }
    fclose(file);
    return 0;
}

static int count_callback_count = 0;
static void count_callback(const milector_book *book, void *user_data)
{
    (void)book;
    int *count = user_data;
    *count += 1;
}

static void benchmark_books(const char *base)
{
    char db_path[MILECTOR_PATH_MAX];
    snprintf(db_path, sizeof db_path, "%s%cmilector_bench.sqlite3", base,
             MILECTOR_PATH_SEP);
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);

    double start = now_ms();
    for (int i = 0; i < BENCH_BOOKS; ++i)
    {
        milector_book book;
        memset(&book, 0, sizeof book);
        snprintf(book.id, sizeof book.id, "bench-%06d", i);
        snprintf(book.title, sizeof book.title, "Documento %06d", i);
        snprintf(book.author, sizeof book.author, "Autor %03d", i % 100);
        snprintf(book.format, sizeof book.format, "txt");
        snprintf(book.relative_path, sizeof book.relative_path,
                 "books/be/nch-%06d.txt", i);
        snprintf(book.original_name, sizeof book.original_name, "doc-%06d.txt",
                 i);
        book.file_size = 1024 + i;
        book.status = (milector_reading_status)(i % 3);
        CHECK(milector_db_insert_book(&db, &book) == MILECTOR_OK);
    }
    double insert_ms = now_ms() - start;

    long long total = 0;
    start = now_ms();
    CHECK(milector_db_count_books(&db, &total) == MILECTOR_OK);
    double count_ms = now_ms() - start;
    CHECK(total == BENCH_BOOKS);

    int listed = 0;
    start = now_ms();
    CHECK(milector_db_list_books(&db, count_callback, &listed) == MILECTOR_OK);
    double list_ms = now_ms() - start;
    CHECK(listed == BENCH_BOOKS);

    int found = 0;
    start = now_ms();
    CHECK(milector_db_search_books(&db, "000005", count_callback,
                                   &found) == MILECTOR_OK);
    double search_ms = now_ms() - start;
    CHECK(found >= 1);

    printf("Biblioteca de %d registros:\n", BENCH_BOOKS);
    printf("  insercion : %8.1f ms\n", insert_ms);
    printf("  conteo    : %8.3f ms\n", count_ms);
    printf("  listado   : %8.3f ms\n", list_ms);
    printf("  busqueda  : %8.3f ms (%d resultado(s))\n", search_ms, found);

    milector_db_close(&db);
    remove(db_path);
}

static void benchmark_layout(const char *base)
{
    char path[MILECTOR_PATH_MAX];
    snprintf(path, sizeof path, "%s%cmilector_bench_big.txt", base,
             MILECTOR_PATH_SEP);
    CHECK(write_repeated(path, BENCH_LINES) == 0);

    milector_text_source source;
    if (milector_source_open(&source, path) != MILECTOR_OK)
    {
        CHECK(0);
        return;
    }

    char page[4096];
    long long offset = 0;
    int eof = 0;
    int pages = 0;
    double start = now_ms();
    while (!eof)
    {
        long long next = offset;
        if (milector_layout_page(&source, offset, 80, 24, page, sizeof page,
                                 &next, &eof) != MILECTOR_OK)
        {
            CHECK(0);
            break;
        }
        if (next <= offset && !eof)
        {
            break;
        }
        offset = next;
        pages++;
    }
    double layout_ms = now_ms() - start;
    printf("Documento de %d lineas:\n", BENCH_LINES);
    printf("  paginas   : %d\n", pages);
    printf("  recorrido : %8.1f ms\n", layout_ms);

    milector_source_close(&source);
    remove(path);
}

int main(int argc, char **argv)
{
    const char *base = (argc > 1) ? argv[1] : ".";

    benchmark_books(base);
    benchmark_layout(base);

    if (failures == 0)
    {
        printf("Rendimiento: mediciones completadas.\n");
        return 0;
    }
    fprintf(stderr, "Rendimiento: %d comprobacion(es) fallaron.\n", failures);
    return 1;
}
