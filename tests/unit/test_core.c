#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/database.h"
#include "milector/error.h"
#include "milector/format.h"
#include "milector/hash.h"
#include "milector/library.h"
#include "milector/markdown.h"
#include "milector/paths.h"
#include "milector/progress.h"
#include "milector/reader.h"
#include "milector/text_layout.h"

static int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "FALLO %s:%d -> %s\n", __FILE__, __LINE__,        \
                    #condition);                                               \
            failures++;                                                        \
        }                                                                      \
    } while (0)

static int write_file(const char *path, const char *content)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL) {
        return -1;
    }
    size_t len = strlen(content);
    size_t written = fwrite(content, 1, len, file);
    fclose(file);
    return written == len ? 0 : -1;
}

static void test_error_messages(void)
{
    CHECK(strcmp(milector_error_message(MILECTOR_OK), "") != 0);
    CHECK(milector_error_message(MILECTOR_ERR_DB_OPEN) != NULL);
    CHECK(milector_error_message(MILECTOR_ERR_MIGRATION) != NULL);
}

static void test_path_join(void)
{
    char out[MILECTOR_PATH_MAX];
    char expected[MILECTOR_PATH_MAX];
    snprintf(expected, sizeof expected, "/data%cbooks", MILECTOR_PATH_SEP);

    CHECK(milector_path_join(out, sizeof out, "/data", "books") == MILECTOR_OK);
    CHECK(strcmp(out, expected) == 0);

    CHECK(milector_path_join(out, sizeof out, "/data/", "books") == MILECTOR_OK);
    CHECK(strcmp(out, "/data/books") == 0);

    CHECK(milector_path_join(out, 3, "/data", "books") ==
          MILECTOR_ERR_BUFFER_TOO_SMALL);

    CHECK(milector_path_join(NULL, 0, "/data", "books") ==
          MILECTOR_ERR_INVALID_ARGUMENT);
}

static void test_path_safety(void)
{
    CHECK(milector_path_is_safe("books/ab/file.pdf") == 1);
    CHECK(milector_path_is_safe("books\\ab\\file.pdf") == 1);
    CHECK(milector_path_is_safe("..") == 0);
    CHECK(milector_path_is_safe("../secret") == 0);
    CHECK(milector_path_is_safe("books/../../etc/passwd") == 0);
    CHECK(milector_path_is_safe("/absolute") == 0);
    CHECK(milector_path_is_safe("C:\\windows") == 0);
    CHECK(milector_path_is_safe("") == 0);
    CHECK(milector_path_is_safe(NULL) == 0);
}

static void test_paths_resolve(void)
{
    milector_paths paths;
    milector_error err = milector_paths_resolve(&paths);
    CHECK(err == MILECTOR_OK);
    CHECK(paths.data_dir[0] != '\0');
    CHECK(strstr(paths.db_path, "library.sqlite3") != NULL);
    CHECK(strstr(paths.books_dir, "books") != NULL);
}

static void test_paths_from_root(const char *base)
{
    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_root_test", base,
             MILECTOR_PATH_SEP);

    milector_paths paths;
    CHECK(milector_paths_from_root(&paths, root) == MILECTOR_OK);
    CHECK(strcmp(paths.root, root) == 0);

    CHECK(milector_paths_ensure_dirs(&paths) == MILECTOR_OK);
    CHECK(milector_platform_is_dir(paths.books_dir) == 1);
    CHECK(milector_platform_is_dir(paths.tmp_dir) == 1);
}

static void test_book_status(void)
{
    CHECK(strcmp(milector_book_status_to_string(MILECTOR_STATUS_UNREAD),
                 "unread") == 0);
    CHECK(milector_book_status_from_string("reading") ==
          MILECTOR_STATUS_READING);
    CHECK(milector_book_status_from_string("finished") ==
          MILECTOR_STATUS_FINISHED);
    CHECK(milector_book_status_from_string("desconocido") ==
          MILECTOR_STATUS_UNREAD);
    CHECK(milector_book_status_from_string(NULL) == MILECTOR_STATUS_UNREAD);
}

static void test_book_id(void)
{
    char first[MILECTOR_BOOK_ID_MAX];
    char second[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(first, sizeof first, NULL);
    milector_book_generate_id(second, sizeof second, NULL);
    CHECK(strlen(first) == 32);
    CHECK(strlen(second) == 32);
    CHECK(strcmp(first, second) != 0);
}

static void test_format_detection(void)
{
    const unsigned char pdf[] = "%PDF-1.7";
    const unsigned char rtf[] = "{\\rtf1";
    const unsigned char text[] = "Hola mundo";
    const unsigned char binary[] = { 0x00, 0x01, 0x02, 0x03 };

    CHECK(strcmp(milector_detect_format("a.pdf", pdf, sizeof pdf - 1),
                 "pdf") == 0);
    CHECK(strcmp(milector_detect_format("nota.md", text, sizeof text - 1),
                 "md") == 0);
    CHECK(strcmp(milector_detect_format("doc.txt", text, sizeof text - 1),
                 "txt") == 0);
    CHECK(strcmp(milector_detect_format("doc.rtf", rtf, sizeof rtf - 1),
                 "rtf") == 0);
    CHECK(strcmp(milector_detect_format("doc.bin", binary, sizeof binary),
                 "unknown") == 0);
    CHECK(strcmp(milector_format_extension("epub"), "epub") == 0);
    CHECK(strcmp(milector_format_extension("desconocido"), "bin") == 0);

    CHECK(milector_format_is_supported("txt") == 1);
    CHECK(milector_format_is_supported("pdf") == 1);
    CHECK(milector_format_is_supported("docx") == 1);
    CHECK(milector_format_is_supported("unknown") == 0);
    CHECK(milector_format_is_supported("bin") == 0);
    CHECK(milector_format_is_supported(NULL) == 0);
}

static void test_hash(void)
{
    milector_hash empty;
    milector_hash_init(&empty);
    char hex[MILECTOR_HASH_HEX_MAX];
    milector_hash_hex(&empty, hex, sizeof hex);
    CHECK(strcmp(hex, "cbf29ce484222325") == 0);

    milector_hash a;
    milector_hash b;
    milector_hash_init(&a);
    milector_hash_init(&b);
    milector_hash_update(&a, "hello", 5);
    milector_hash_update(&b, "hello", 5);
    CHECK(milector_hash_value(&a) == milector_hash_value(&b));

    milector_hash c;
    milector_hash_init(&c);
    milector_hash_update(&c, "hellp", 5);
    CHECK(milector_hash_value(&a) != milector_hash_value(&c));
}

static void test_database_roundtrip(const char *db_path)
{
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_schema_version(&db) == 0);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);
    CHECK(milector_db_schema_version(&db) == MILECTOR_SCHEMA_VERSION);

    long long total = -1;
    CHECK(milector_db_count_books(&db, &total) == MILECTOR_OK);
    CHECK(total == 0);

    milector_book book;
    memset(&book, 0, sizeof book);
    snprintf(book.id, sizeof book.id, "id-1");
    snprintf(book.title, sizeof book.title, "El Quijote");
    snprintf(book.author, sizeof book.author, "Cervantes");
    snprintf(book.format, sizeof book.format, "txt");
    snprintf(book.relative_path, sizeof book.relative_path, "books/id-1");
    snprintf(book.original_name, sizeof book.original_name, "quijote.txt");
    snprintf(book.file_hash, sizeof book.file_hash, "0123456789abcdef");
    book.file_size = 1234;
    book.status = MILECTOR_STATUS_READING;

    CHECK(milector_db_insert_book(&db, &book) == MILECTOR_OK);
    CHECK(milector_db_count_books(&db, &total) == MILECTOR_OK);
    CHECK(total == 1);

    milector_book fetched;
    CHECK(milector_db_get_book(&db, "id-1", &fetched) == MILECTOR_OK);
    CHECK(strcmp(fetched.title, "El Quijote") == 0);
    CHECK(fetched.status == MILECTOR_STATUS_READING);
    CHECK(strcmp(fetched.file_hash, "0123456789abcdef") == 0);

    milector_book duplicate;
    CHECK(milector_db_find_duplicate(&db, "0123456789abcdef", 1234,
                                     &duplicate) == MILECTOR_OK);
    CHECK(strcmp(duplicate.id, "id-1") == 0);

    milector_db_close(&db);

    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_count_books(&db, &total) == MILECTOR_OK);
    CHECK(total == 1);
    CHECK(milector_db_delete_book(&db, "id-1") == MILECTOR_OK);
    CHECK(milector_db_count_books(&db, &total) == MILECTOR_OK);
    CHECK(total == 0);
    milector_db_close(&db);

    remove(db_path);
}

static void test_book_codes(const char *db_path)
{
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);

    milector_book first;
    memset(&first, 0, sizeof first);
    snprintf(first.id, sizeof first.id, "aaa");
    snprintf(first.title, sizeof first.title, "Primero");
    snprintf(first.format, sizeof first.format, "txt");
    snprintf(first.relative_path, sizeof first.relative_path, "books/aaa.txt");
    snprintf(first.original_name, sizeof first.original_name, "aaa.txt");
    CHECK(milector_db_insert_book(&db, &first) == MILECTOR_OK);

    milector_book second;
    memset(&second, 0, sizeof second);
    snprintf(second.id, sizeof second.id, "bbb");
    snprintf(second.title, sizeof second.title, "Segundo");
    snprintf(second.format, sizeof second.format, "txt");
    snprintf(second.relative_path, sizeof second.relative_path, "books/bbb.txt");
    snprintf(second.original_name, sizeof second.original_name, "bbb.txt");
    CHECK(milector_db_insert_book(&db, &second) == MILECTOR_OK);

    milector_book fetched;
    CHECK(milector_db_get_book(&db, "aaa", &fetched) == MILECTOR_OK);
    CHECK(fetched.code == 1);
    CHECK(milector_db_get_book(&db, "bbb", &fetched) == MILECTOR_OK);
    CHECK(fetched.code == 2);

    CHECK(milector_db_get_book_by_code(&db, 2, &fetched) == MILECTOR_OK);
    CHECK(strcmp(fetched.id, "bbb") == 0);

    /* Al eliminar el primer documento su code queda libre y se reutiliza. */
    CHECK(milector_db_delete_book(&db, "aaa") == MILECTOR_OK);
    long long next = 0;
    CHECK(milector_db_next_book_code(&db, &next) == MILECTOR_OK);
    CHECK(next == 1);
    CHECK(milector_db_get_book_by_code(&db, 1, &fetched) ==
          MILECTOR_ERR_NOT_FOUND);

    milector_db_close(&db);
    remove(db_path);
}

typedef struct search_result {
    int count;
    char first_id[MILECTOR_BOOK_ID_MAX];
} search_result;static void search_callback(const milector_book *book, void *user_data)
{
    search_result *result = user_data;
    if (result->count == 0) {
        snprintf(result->first_id, sizeof result->first_id, "%s", book->id);
    }
    result->count++;
}

static void test_search(const char *db_path)
{
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);

    const char *rows[] = {
        "INSERT INTO books (id,title,author,format,relative_path,original_name)"
        " VALUES ('1','El Quijote','Cervantes','txt','books/1','quijote.txt');",
        "INSERT INTO books (id,title,author,format,relative_path,original_name)"
        " VALUES ('2','El Hobbit','Tolkien','epub','books/2','hobbit.epub');",
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i) {
        CHECK(sqlite3_exec(db.handle, rows[i], NULL, NULL, NULL) == SQLITE_OK);
    }

    search_result by_title = { 0 };
    CHECK(milector_db_search_books(&db, "quijote", search_callback,
                                   &by_title) == MILECTOR_OK);
    CHECK(by_title.count == 1);
    CHECK(strcmp(by_title.first_id, "1") == 0);

    search_result by_author = { 0 };
    CHECK(milector_db_search_books(&db, "tolkien", search_callback,
                                   &by_author) == MILECTOR_OK);
    CHECK(by_author.count == 1);
    CHECK(strcmp(by_author.first_id, "2") == 0);

    search_result by_name = { 0 };
    CHECK(milector_db_search_books(&db, "hobbit", search_callback,
                                   &by_name) == MILECTOR_OK);
    CHECK(by_name.count == 1);

    search_result empty = { 0 };
    CHECK(milector_db_search_books(&db, "inexistente", search_callback,
                                   &empty) == MILECTOR_OK);
    CHECK(empty.count == 0);

    CHECK(milector_db_search_books(&db, "x", NULL, NULL) ==
          MILECTOR_ERR_INVALID_ARGUMENT);

    milector_db_close(&db);
    remove(db_path);
}

static void test_library_import_roundtrip(const char *base)
{
    char id[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(id, sizeof id, NULL);

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_lib_%s", base,
             MILECTOR_PATH_SEP, id);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    char source[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(source, sizeof source, base,
                             "origen_test.txt") == MILECTOR_OK);
    CHECK(write_file(source, "Hola mundo UTF-8: tildes y mas texto.\n") == 0);

    milector_book book;
    CHECK(milector_library_import(&library, source, &book) == MILECTOR_OK);
    CHECK(strcmp(book.format, "txt") == 0);
    CHECK(book.file_size > 0);
    CHECK(book.id[0] != '\0');

    char abs_path[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(abs_path, sizeof abs_path, root,
                             book.relative_path) == MILECTOR_OK);
    CHECK(milector_platform_is_regular_file(abs_path) == 1);

    /* Importar de nuevo el mismo archivo debe detectar el duplicado. */
    milector_book duplicate;
    CHECK(milector_library_import(&library, source, &duplicate) ==
          MILECTOR_ERR_ALREADY_EXISTS);
    CHECK(strcmp(duplicate.id, book.id) == 0);

    long long total = 0;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 1);

    /* Una ruta inexistente no debe crear nada. */
    milector_book missing;
    CHECK(milector_library_import(&library, "no_existe_xyz.bin", &missing) ==
          MILECTOR_ERR_NOT_FOUND);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 1);

    CHECK(milector_library_remove(&library, book.id) == MILECTOR_OK);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 0);
    CHECK(milector_platform_is_regular_file(abs_path) == 0);

    milector_library_close(&library);
    remove(source);
}

static void test_utf8(void)
{
    CHECK(milector_utf8_strwidth("abc") == 3);
    CHECK(milector_utf8_strwidth("\xC3\xA1\xC3\xA9") == 2);         /* ae  */
    CHECK(milector_utf8_strwidth("\xE6\x97\xA5\xE6\x9C\xAC") == 4); /* CJK */

    unsigned int codepoint = 0;
    CHECK(milector_utf8_decode((const unsigned char *)"A", 1, &codepoint) ==
          1);
    CHECK(codepoint == 'A');
    CHECK(milector_utf8_decode((const unsigned char *)"\xC3\xA1", 2,
                               &codepoint) == 2);
    CHECK(codepoint == 0xE1);
    CHECK(milector_utf8_decode((const unsigned char *)"\xC3", 1, &codepoint) ==
          0);
}

static void test_layout(const char *base)
{
    char path[MILECTOR_PATH_MAX];
    snprintf(path, sizeof path, "%s%cmilector_layout_test.txt", base,
             MILECTOR_PATH_SEP);

    char buffer[256];
    long long next = 0;
    int eof = 0;

    CHECK(write_file(path, "abcdefghij\n") == 0);
    milector_text_source source;
    CHECK(milector_source_open(&source, path) == MILECTOR_OK);
    CHECK(milector_source_size(&source) == 11);

    CHECK(milector_layout_page(&source, 0, 4, 1, buffer, sizeof buffer, &next,
                               &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "abcd\n") == 0);
    CHECK(next == 4);
    CHECK(eof == 0);

    CHECK(milector_layout_page(&source, next, 4, 1, buffer, sizeof buffer,
                               &next, &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "efgh\n") == 0);
    CHECK(next == 8);

    CHECK(milector_layout_page(&source, next, 4, 1, buffer, sizeof buffer,
                               &next, &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "ij\n") == 0);
    CHECK(next == 11);
    CHECK(eof == 1);
    milector_source_close(&source);

    /* CRLF y lineas vacias. */
    CHECK(write_file(path, "a\r\n\r\nb\r\n") == 0);
    CHECK(milector_source_open(&source, path) == MILECTOR_OK);
    CHECK(milector_layout_page(&source, 0, 10, 1, buffer, sizeof buffer, &next,
                               &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "a\n") == 0);
    CHECK(next == 3);
    CHECK(milector_layout_page(&source, next, 10, 1, buffer, sizeof buffer,
                               &next, &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "\n") == 0);
    CHECK(next == 5);
    CHECK(milector_layout_page(&source, next, 10, 1, buffer, sizeof buffer,
                               &next, &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "b\n") == 0);
    CHECK(next == 8);
    CHECK(eof == 1);
    milector_source_close(&source);

    /* Ajuste por palabras. */
    CHECK(write_file(path, "foo bar baz\n") == 0);
    CHECK(milector_source_open(&source, path) == MILECTOR_OK);
    CHECK(milector_layout_page(&source, 0, 7, 1, buffer, sizeof buffer, &next,
                               &eof) == MILECTOR_OK);
    CHECK(strcmp(buffer, "foo bar\n") == 0);
    CHECK(next == 8);
    milector_source_close(&source);

    remove(path);
}

static void test_progress(const char *db_path)
{
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);
    CHECK(sqlite3_exec(db.handle,
                       "INSERT INTO books"
                       " (id,title,format,relative_path,original_name)"
                       " VALUES ('1','Demo','txt','books/1','demo.txt');",
                       NULL, NULL, NULL) == SQLITE_OK);

    char location[64];
    milector_progress_format_offset(123, location, sizeof location);
    CHECK(strcmp(location, "123") == 0);

    char page_location[64];
    milector_progress_format_page(7, page_location, sizeof page_location);
    CHECK(strcmp(page_location, "p:7") == 0);
    long long page = 0;
    CHECK(milector_progress_parse_page("p:12", &page) == MILECTOR_OK);
    CHECK(page == 12);
    CHECK(milector_progress_parse_page("12", &page) == MILECTOR_ERR_FORMAT);
    CHECK(milector_progress_parse_page("p:0", &page) == MILECTOR_ERR_FORMAT);

    long long offset = 0;
    CHECK(milector_progress_parse_offset("456", &offset) == MILECTOR_OK);
    CHECK(offset == 456);
    CHECK(milector_progress_parse_offset("12x", &offset) ==
          MILECTOR_ERR_FORMAT);

    milector_reading_progress progress;
    CHECK(milector_progress_load(&db, "1", &progress) == MILECTOR_OK);
    CHECK(progress.found == 0);

    CHECK(milector_progress_save(&db, "1", "123", 0.5, "paged") ==
          MILECTOR_OK);
    CHECK(milector_progress_load(&db, "1", &progress) == MILECTOR_OK);
    CHECK(progress.found == 1);
    CHECK(progress.ratio > 0.49 && progress.ratio < 0.51);
    CHECK(strcmp(progress.location, "123") == 0);
    CHECK(strcmp(progress.reading_mode, "paged") == 0);

    CHECK(milector_db_set_status(&db, "1", "reading") == MILECTOR_OK);

    milector_db_close(&db);
    remove(db_path);
}

static void test_collections(const char *db_path)
{
    remove(db_path);

    milector_database db;
    CHECK(milector_db_open(&db, db_path) == MILECTOR_OK);
    CHECK(milector_db_migrate(&db) == MILECTOR_OK);

    const char *rows[] = {
        "INSERT INTO books (id,title,author,format,relative_path,original_name)"
        " VALUES ('1','Ana','Autora','txt','books/1','ana.txt');",
        "INSERT INTO books (id,title,author,format,relative_path,original_name)"
        " VALUES ('2','Zoe','Autor','txt','books/2','zoe.txt');",
    };
    for (size_t i = 0; i < sizeof rows / sizeof rows[0]; ++i)
    {
        CHECK(sqlite3_exec(db.handle, rows[i], NULL, NULL, NULL) == SQLITE_OK);
    }

    long long collection_id = 0;
    CHECK(milector_db_create_collection(&db, "Favoritos", "coleccion",
                                        &collection_id) == MILECTOR_OK);
    CHECK(collection_id > 0);
    CHECK(milector_db_create_collection(&db, "Favoritos", NULL, NULL) ==
          MILECTOR_ERR_ALREADY_EXISTS);

    CHECK(milector_db_add_book_to_collection(&db, collection_id, "1") ==
          MILECTOR_OK);
    long long count = 0;
    CHECK(milector_db_count_collection_books(&db, collection_id, &count) ==
          MILECTOR_OK);
    CHECK(count == 1);

    milector_book_query query;
    search_result result;

    memset(&query, 0, sizeof query);
    query.collection_id = collection_id;
    query.sort = MILECTOR_SORT_TITLE;
    result = (search_result){ 0 };
    CHECK(milector_db_query_books(&db, &query, search_callback, &result) ==
          MILECTOR_OK);
    CHECK(result.count == 1 && strcmp(result.first_id, "1") == 0);

    CHECK(milector_db_set_favorite(&db, "1", 1) == MILECTOR_OK);
    memset(&query, 0, sizeof query);
    query.favorite_only = 1;
    result = (search_result){ 0 };
    CHECK(milector_db_query_books(&db, &query, search_callback, &result) ==
          MILECTOR_OK);
    CHECK(result.count == 1);

    memset(&query, 0, sizeof query);
    query.status = "unread";
    result = (search_result){ 0 };
    CHECK(milector_db_query_books(&db, &query, search_callback, &result) ==
          MILECTOR_OK);
    CHECK(result.count == 2);

    memset(&query, 0, sizeof query);
    query.descending = 1;
    result = (search_result){ 0 };
    CHECK(milector_db_query_books(&db, &query, search_callback, &result) ==
          MILECTOR_OK);
    CHECK(strcmp(result.first_id, "2") == 0);

    CHECK(milector_db_remove_book_from_collection(&db, collection_id, "1") ==
          MILECTOR_OK);
    CHECK(milector_db_delete_collection(&db, collection_id) == MILECTOR_OK);

    milector_db_close(&db);
    remove(db_path);
}

static void test_markdown(void)
{
    const char *input =
        "# Titulo\n\nParrafo con **negrita** y `codigo` y _cursiva_.\n\n"
        "- uno\n- dos\n\n[enlace](http://ejemplo)\n";
    char *text = NULL;
    size_t length = 0;
    CHECK(milector_markdown_render(input, strlen(input), &text, &length) ==
          MILECTOR_OK);
    CHECK(text != NULL);
    if (text != NULL)
    {
        CHECK(strstr(text, "Titulo") != NULL);
        CHECK(strstr(text, "negrita") != NULL);
        CHECK(strstr(text, "codigo") != NULL);
        CHECK(strstr(text, "cursiva") != NULL);
        CHECK(strstr(text, "*") == NULL);
        CHECK(strstr(text, "enlace") != NULL);
        CHECK(strstr(text, "http://ejemplo") == NULL);
        free(text);
    }
}

static milector_reader *open_fixture(const char *fixtures, const char *name)
{
    char path[MILECTOR_PATH_MAX];
    if (milector_path_join(path, sizeof path, fixtures, name) != MILECTOR_OK)
    {
        fprintf(stderr, "FALLO: no se pudo componer la ruta de %s\n", name);
        failures++;
        return NULL;
    }
    if (!milector_platform_is_regular_file(path))
    {
        fprintf(stderr, "FALLO: falta el fixture %s\n", path);
        failures++;
        return NULL;
    }
    milector_reader *reader = NULL;
    if (milector_reader_open(path, &reader) != MILECTOR_OK || reader == NULL)
    {
        fprintf(stderr, "FALLO: no se pudo abrir %s\n", name);
        failures++;
        return NULL;
    }
    return reader;
}

static void test_pdf(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample.pdf");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "pdf") == 0);
    CHECK(reader->fixed_pages == 1);
    CHECK(strcmp(reader->title, "Documento de Prueba PDF") == 0);
    CHECK(strcmp(reader->author, "Autor PDF") == 0);
    CHECK(reader->chapter_count == 2);
    if (reader->chapter_count == 2)
    {
        CHECK(strcmp(reader->chapters[0].title, "Pagina 1") == 0);
        CHECK(strcmp(reader->chapters[1].title, "Pagina 2") == 0);
        CHECK(reader->chapters[1].offset > reader->chapters[0].offset);
    }
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Hola mundo desde MiLectorC.") != NULL);
        CHECK(strstr(content, "Segunda linea con tildes") != NULL);
        CHECK(strstr(content, "Pagina dos del documento PDF.") != NULL);
    }
    milector_reader_free(reader);
}

static void test_pdf_flate(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample_flate.pdf");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "pdf") == 0);
    CHECK(reader->chapter_count == 2);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Hola mundo desde MiLectorC.") != NULL);
        CHECK(strstr(content, "Pagina dos del documento PDF.") != NULL);
    }
    milector_reader_free(reader);
}

static void test_html(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample.html");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "html") == 0);
    CHECK(strcmp(reader->title, "Documento HTML de prueba") == 0);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Titulo HTML") != NULL);
        CHECK(strstr(content, "negrita") != NULL);
        CHECK(strstr(content, "Segundo parrafo.") != NULL);
        CHECK(strstr(content, "no debe aparecer") == NULL);
        CHECK(strstr(content, "\xC3\xA1") != NULL);
        CHECK(strstr(content, "\xC3\xB1") != NULL);
    }
    milector_reader_free(reader);
}

static void test_rtf(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample.rtf");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "rtf") == 0);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Hola mundo RTF.") != NULL);
        CHECK(strstr(content, "Segunda linea") != NULL);
        CHECK(strstr(content, "\xC3\xA1") != NULL);
        CHECK(strstr(content, "\xC3\xA9") != NULL);
        CHECK(strstr(content, "fonttbl") == NULL);
    }
    milector_reader_free(reader);
}

static void test_docx(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample.docx");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "docx") == 0);
    CHECK(strcmp(reader->title, "Documento DOCX de prueba") == 0);
    CHECK(strcmp(reader->author, "Autor DOCX") == 0);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Hola mundo DOCX.") != NULL);
        CHECK(strstr(content, "Segundo parrafo con varias ejecuciones.") !=
              NULL);
    }
    milector_reader_free(reader);
}

static void test_odt(const char *fixtures)
{
    milector_reader *reader = open_fixture(fixtures, "sample.odt");
    if (reader == NULL)
    {
        return;
    }
    CHECK(strcmp(reader->format, "odt") == 0);
    CHECK(strcmp(reader->title, "Documento ODT de prueba") == 0);
    CHECK(strcmp(reader->author, "Autor ODT") == 0);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Titulo ODT") != NULL);
        CHECK(strstr(content, "Primer parrafo ODT con estilo.") != NULL);
        CHECK(strstr(content, "Segundo parrafo.") != NULL);
    }
    milector_reader_free(reader);
}

static void test_markdown_title(const char *base)
{
    char path[MILECTOR_PATH_MAX];
    snprintf(path, sizeof path, "%s%cmilector_md_title.md", base,
             MILECTOR_PATH_SEP);
    CHECK(write_file(path, "# Mi Titulo Markdown\n\nParrafo de prueba.\n") == 0);

    milector_reader *reader = NULL;
    CHECK(milector_reader_open(path, &reader) == MILECTOR_OK);
    if (reader != NULL)
    {
        CHECK(strcmp(reader->format, "md") == 0);
        CHECK(strcmp(reader->title, "Mi Titulo Markdown") == 0);
        milector_reader_free(reader);
    }
    remove(path);
}

static void test_epub(const char *fixtures)
{
    char path[MILECTOR_PATH_MAX];
    if (milector_path_join(path, sizeof path, fixtures, "sample.epub") !=
        MILECTOR_OK)
    {
        fprintf(stderr, "FALLO: no se pudo componer la ruta del EPUB\n");
        failures++;
        return;
    }
    if (!milector_platform_is_regular_file(path))
    {
        fprintf(stderr, "FALLO: falta el fixture %s\n", path);
        failures++;
        return;
    }

    milector_reader *reader = NULL;
    CHECK(milector_reader_open(path, &reader) == MILECTOR_OK);
    if (reader == NULL)
    {
        return;
    }

    CHECK(strcmp(reader->format, "epub") == 0);
    CHECK(strcmp(reader->title, "El Libro de Prueba") == 0);
    CHECK(strcmp(reader->author, "Autor Ejemplo") == 0);
    CHECK(reader->chapter_count == 2);
    if (reader->chapter_count == 2)
    {
        CHECK(reader->chapters[0].offset == 0);
        CHECK(reader->chapters[1].offset > reader->chapters[0].offset);
        CHECK(strstr(reader->chapters[0].title, "Capitulo Uno") != NULL);
    }

    CHECK(milector_source_size(&reader->source) > 0);
    const char *content = (const char *)reader->source.memory;
    CHECK(content != NULL);
    if (content != NULL)
    {
        CHECK(strstr(content, "Hola mundo") != NULL);
        CHECK(strstr(content, "segundo capitulo") != NULL);
        CHECK(strstr(content, "etiqueta") != NULL);
    }

    milector_reader_free(reader);
}

int main(int argc, char **argv)
{
    const char *base = (argc > 1) ? argv[1] : ".";
    const char *fixtures = (argc > 2) ? argv[2] : ".";

    test_error_messages();
    test_path_join();
    test_path_safety();
    test_paths_resolve();
    test_paths_from_root(base);
    test_book_status();
    test_book_id();
    test_format_detection();
    test_hash();
    test_utf8();
    test_layout(base);
    test_markdown();
    test_markdown_title(base);
    test_epub(fixtures);
    test_pdf(fixtures);
    test_pdf_flate(fixtures);
    test_html(fixtures);
    test_rtf(fixtures);
    test_docx(fixtures);
    test_odt(fixtures);

    char db_path[MILECTOR_PATH_MAX];
    if (milector_path_join(db_path, sizeof db_path, base,
                           "milector_test.sqlite3") == MILECTOR_OK) {
        test_database_roundtrip(db_path);
    } else {
        fprintf(stderr, "FALLO: no se pudo componer la ruta de prueba\n");
        failures++;
    }

    char search_db[MILECTOR_PATH_MAX];
    if (milector_path_join(search_db, sizeof search_db, base,
                           "milector_search.sqlite3") == MILECTOR_OK) {
        test_search(search_db);
    }

    char codes_db[MILECTOR_PATH_MAX];
    if (milector_path_join(codes_db, sizeof codes_db, base,
                           "milector_codes.sqlite3") == MILECTOR_OK) {
        test_book_codes(codes_db);
    }

    char collections_db[MILECTOR_PATH_MAX];
    if (milector_path_join(collections_db, sizeof collections_db, base,
                           "milector_collections.sqlite3") == MILECTOR_OK) {
        test_collections(collections_db);
    }

    test_library_import_roundtrip(base);

    char progress_db[MILECTOR_PATH_MAX];
    if (milector_path_join(progress_db, sizeof progress_db, base,
                           "milector_progress.sqlite3") == MILECTOR_OK) {
        test_progress(progress_db);
    }

    if (failures == 0) {
        printf("Todas las pruebas pasaron.\n");
        return 0;
    }

    fprintf(stderr, "%d prueba(s) fallaron.\n", failures);
    return 1;
}
