/*
 * Pruebas de integracion de MiLectorC.
 *
 * Ejercitan el servicio de biblioteca completo (rutas + SQLite + importador)
 * y el ciclo de vida de los datos: importacion de varios formatos,
 * persistencia entre aperturas, deteccion de duplicados, eliminacion,
 * restauracion del progreso y copias de seguridad con restauracion.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "milector/database.h"
#include "milector/library.h"
#include "milector/paths.h"
#include "milector/progress.h"

static int failures = 0;

#define CHECK(condition)                                                       \
    do {                                                                       \
        if (!(condition)) {                                                    \
            fprintf(stderr, "FALLO %s:%d -> %s\n", __FILE__, __LINE__,        \
                    #condition);                                               \
            failures++;                                                        \
        }                                                                      \
    } while (0)

static int write_text(const char *path, const char *content)
{
    FILE *file = fopen(path, "wb");
    if (file == NULL)
    {
        return -1;
    }
    size_t len = strlen(content);
    size_t written = fwrite(content, 1, len, file);
    fclose(file);
    return written == len ? 0 : -1;
}

static void bookmark_counter(const milector_bookmark *bookmark, void *user_data)
{
    (void)bookmark;
    (*(int *)user_data)++;
}

static void annotation_counter(const milector_annotation *annotation,
                               void *user_data)
{
    (void)annotation;
    (*(int *)user_data)++;
}

static void session_counter(const milector_reading_session *session,
                            void *user_data)
{
    (void)session;
    (*(int *)user_data)++;
}

static void test_full_cycle(const char *base, const char *fixtures)
{
    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "integracion");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_integration_%s", base,
             MILECTOR_PATH_SEP, token);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    /* Importacion de TXT, PDF y EPUB. */
    char txt_source[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(txt_source, sizeof txt_source, base,
                             "integracion_origen.txt") == MILECTOR_OK);
    CHECK(write_text(txt_source,
                     "Capitulo uno.\n\nTexto de integracion con tildes: accion, nino.\n") == 0);

    milector_book from_txt;
    CHECK(milector_library_import(&library, txt_source, &from_txt) ==
          MILECTOR_OK);
    CHECK(strcmp(from_txt.format, "txt") == 0);

    char pdf_fixture[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(pdf_fixture, sizeof pdf_fixture, fixtures,
                             "sample.pdf") == MILECTOR_OK);
    milector_book from_pdf;
    CHECK(milector_library_import(&library, pdf_fixture, &from_pdf) ==
          MILECTOR_OK);
    CHECK(strcmp(from_pdf.format, "pdf") == 0);

    char epub_fixture[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(epub_fixture, sizeof epub_fixture, fixtures,
                             "sample.epub") == MILECTOR_OK);
    milector_book from_epub;
    CHECK(milector_library_import(&library, epub_fixture, &from_epub) ==
          MILECTOR_OK);
    CHECK(strcmp(from_epub.format, "epub") == 0);

    long long total = 0;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);

    /* Deteccion de duplicados al reimportar el mismo archivo. */
    milector_book duplicate;
    CHECK(milector_library_import(&library, txt_source, &duplicate) ==
          MILECTOR_ERR_ALREADY_EXISTS);
    CHECK(strcmp(duplicate.id, from_txt.id) == 0);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);

    /* Una ruta inexistente no altera la biblioteca. */
    milector_book missing;
    CHECK(milector_library_import(&library, "ruta_inexistente_qwerty.bin",
                                  &missing) == MILECTOR_ERR_NOT_FOUND);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);

    /* Progreso: guardar y recuperar. */
    CHECK(milector_library_progress_save(&library, from_txt.id, "48", 0.25,
                                         "paged") == MILECTOR_OK);
    milector_reading_progress progress;
    CHECK(milector_library_progress_load(&library, from_txt.id, &progress) ==
          MILECTOR_OK);
    CHECK(progress.found == 1);
    CHECK(strcmp(progress.location, "48") == 0);
    CHECK(progress.ratio > 0.24 && progress.ratio < 0.26);

    /* Marcadores, notas y sesiones (RF-04 y RF-05). */
    long long bookmark_id = 0;
    CHECK(milector_library_add_bookmark(&library, from_txt.id, "48", "Inicio",
                                        &bookmark_id) == MILECTOR_OK);
    CHECK(bookmark_id > 0);
    int bookmark_count = 0;
    CHECK(milector_library_list_bookmarks(&library, from_txt.id,
                                          bookmark_counter,
                                          &bookmark_count) == MILECTOR_OK);
    CHECK(bookmark_count == 1);
    CHECK(milector_library_delete_bookmark(&library, bookmark_id) ==
          MILECTOR_OK);

    long long note_id = 0;
    CHECK(milector_library_add_annotation(&library, from_txt.id, "48",
                                          "nota de integracion",
                                          &note_id) == MILECTOR_OK);
    CHECK(note_id > 0);
    int note_count = 0;
    CHECK(milector_library_list_annotations(&library, from_txt.id,
                                            annotation_counter,
                                            &note_count) == MILECTOR_OK);
    CHECK(note_count == 1);

    CHECK(milector_library_add_session(&library, from_txt.id, 42) ==
          MILECTOR_OK);
    long long seconds = 0;
    CHECK(milector_library_total_reading_seconds(&library, from_txt.id,
                                                 &seconds) == MILECTOR_OK);
    CHECK(seconds == 42);
    int session_count = 0;
    CHECK(milector_library_list_sessions(&library, from_txt.id,
                                         session_counter,
                                         &session_count) == MILECTOR_OK);
    CHECK(session_count == 1);

    /* Copia de seguridad. */
    char backup_path[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(backup_path, sizeof backup_path, root,
                             "backup.sqlite3") == MILECTOR_OK);
    char used[MILECTOR_PATH_MAX];
    CHECK(milector_library_backup(&library, backup_path, used,
                                  sizeof used) == MILECTOR_OK);
    CHECK(strcmp(used, backup_path) == 0);
    CHECK(milector_platform_is_regular_file(backup_path) == 1);

    /* Eliminacion y restauracion desde la copia. */
    CHECK(milector_library_remove(&library, from_pdf.id) == MILECTOR_OK);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 2);

    CHECK(milector_library_restore(&library, backup_path) == MILECTOR_OK);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);

    /* Persistencia: cerrar y reabrir conserva los registros y el progreso. */
    milector_library_close(&library);

    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);
    CHECK(milector_library_progress_load(&library, from_txt.id, &progress) ==
          MILECTOR_OK);
    CHECK(progress.found == 1);
    CHECK(strcmp(progress.location, "48") == 0);

    milector_book fetched;
    CHECK(milector_library_get(&library, from_epub.id, &fetched) ==
          MILECTOR_OK);
    CHECK(strcmp(fetched.format, "epub") == 0);

    milector_library_close(&library);
    remove(txt_source);
}

/* Una restauracion de un archivo inexistente debe fallar sin corromper nada. */
static void test_restore_missing(const char *base)
{
    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "restore");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_restore_%s", base,
             MILECTOR_PATH_SEP, token);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);
    CHECK(milector_library_restore(&library, "no_existe_copia.sqlite3") ==
          MILECTOR_ERR_NOT_FOUND);
    long long total = -1;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 0);
    milector_library_close(&library);
}

/* El limite configurable de tamano impide importar archivos mayores. */
static void test_import_size_limit(const char *base)
{
#if defined(_WIN32)
    _putenv_s("MILECTOR_MAX_IMPORT_BYTES", "8");
#else
    setenv("MILECTOR_MAX_IMPORT_BYTES", "8", 1);
#endif

    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "limite");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_limit_%s", base,
             MILECTOR_PATH_SEP, token);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    char source[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(source, sizeof source, base,
                             "integracion_grande.txt") == MILECTOR_OK);
    CHECK(write_text(source,
                     "Este archivo supera el limite configurado de ocho bytes.\n") == 0);

    milector_book book;
    CHECK(milector_library_import(&library, source, &book) ==
          MILECTOR_ERR_UNSUPPORTED);
    long long total = -1;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 0);
    milector_library_close(&library);
    remove(source);

#if defined(_WIN32)
    _putenv_s("MILECTOR_MAX_IMPORT_BYTES", "");
#else
    unsetenv("MILECTOR_MAX_IMPORT_BYTES");
#endif
}

/* Importacion de una carpeta completa, con y sin recursividad. */
static void test_directory_import(const char *base)
{
    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "carpeta");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_dir_%s", base, MILECTOR_PATH_SEP,
             token);
    char folder[MILECTOR_PATH_MAX];
    snprintf(folder, sizeof folder, "%s%ccarpeta_%s", base,
             MILECTOR_PATH_SEP, token);
    char sub[MILECTOR_PATH_MAX];

    if (milector_platform_mkdir(folder) != 0 &&
            !milector_platform_is_dir(folder))
    {
        CHECK(0);
        return;
    }
    CHECK(milector_path_join(sub, sizeof sub, folder, "sub") == MILECTOR_OK);
    if (milector_platform_mkdir(sub) != 0 && !milector_platform_is_dir(sub))
    {
        CHECK(0);
        return;
    }

    char a[MILECTOR_PATH_MAX];
    char b[MILECTOR_PATH_MAX];
    char hidden[MILECTOR_PATH_MAX];
    char c[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(a, sizeof a, folder, "a.txt") == MILECTOR_OK);
    CHECK(milector_path_join(b, sizeof b, folder, "b.md") == MILECTOR_OK);
    CHECK(milector_path_join(hidden, sizeof hidden, folder, ".oculto.txt") ==
          MILECTOR_OK);
    CHECK(milector_path_join(c, sizeof c, sub, "c.txt") == MILECTOR_OK);
    CHECK(write_text(a, "Documento A en una carpeta.\n") == 0);
    CHECK(write_text(b, "# Titulo B\n\nContenido.\n") == 0);
    CHECK(write_text(hidden, "No debe importarse.\n") == 0);
    CHECK(write_text(c, "Documento C en subcarpeta.\n") == 0);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    milector_import_stats stats;
    CHECK(milector_library_import_tree(&library, folder, 0, NULL, NULL,
                                       &stats) == MILECTOR_OK);
    CHECK(stats.imported == 2);
    CHECK(stats.skipped == 1);
    CHECK(stats.failed == 0);

    long long total = 0;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 2);

    CHECK(milector_library_import_tree(&library, folder, 1, NULL, NULL,
                                       &stats) == MILECTOR_OK);
    CHECK(stats.imported == 1);
    CHECK(stats.duplicates == 2);
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 3);

    milector_library_close(&library);
    remove(a);
    remove(b);
    remove(hidden);
    remove(c);
}

/* La importacion forzada registra una copia nueva ignorando duplicados. */
static void test_force_import(const char *base)
{
    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "forzado");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_force_%s", base,
             MILECTOR_PATH_SEP, token);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    char source[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(source, sizeof source, base,
                             "integracion_forzado.txt") == MILECTOR_OK);
    CHECK(write_text(source, "Documento para importacion forzada.\n") == 0);

    milector_book first;
    CHECK(milector_library_import(&library, source, &first) == MILECTOR_OK);

    milector_book duplicate;
    CHECK(milector_library_import(&library, source, &duplicate) ==
          MILECTOR_ERR_ALREADY_EXISTS);
    CHECK(strcmp(duplicate.id, first.id) == 0);

    milector_book copy;
    CHECK(milector_library_import_ex(&library, source, 1, &copy) ==
          MILECTOR_OK);
    CHECK(strcmp(copy.id, first.id) != 0);

    long long total = 0;
    CHECK(milector_library_count(&library, &total) == MILECTOR_OK);
    CHECK(total == 2);

    milector_library_close(&library);
    remove(source);
}

/* La carpeta de entrada Documentos/MiLectorC/Biblioteca se crea al pedirla. */
static void test_inbox_dir(const char *base)
{
#if defined(_WIN32)
    _putenv_s("USERPROFILE", base);
#else
    setenv("HOME", base, 1);
#endif

    char inbox[MILECTOR_PATH_MAX];
    CHECK(milector_paths_inbox_dir(inbox, sizeof inbox) == MILECTOR_OK);
    CHECK(strstr(inbox, "MiLectorC") != NULL);
    CHECK(strstr(inbox, "Biblioteca") != NULL);
    CHECK(milector_platform_is_dir(inbox) == 1);

#if defined(_WIN32)
    _putenv_s("USERPROFILE", "");
#else
    unsetenv("HOME");
#endif
}

/* El identificador visible es entero y se reutiliza al eliminar. */
static void test_reusable_code(const char *base)
{
    char token[MILECTOR_BOOK_ID_MAX];
    milector_book_generate_id(token, sizeof token, "codigo");

    char root[MILECTOR_PATH_MAX];
    snprintf(root, sizeof root, "%s%cmilector_code_%s", base,
             MILECTOR_PATH_SEP, token);

    milector_library library;
    CHECK(milector_library_open_root(&library, root) == MILECTOR_OK);

    char f1[MILECTOR_PATH_MAX];
    char f2[MILECTOR_PATH_MAX];
    char f3[MILECTOR_PATH_MAX];
    CHECK(milector_path_join(f1, sizeof f1, base, "codigo_1.txt") ==
          MILECTOR_OK);
    CHECK(milector_path_join(f2, sizeof f2, base, "codigo_2.txt") ==
          MILECTOR_OK);
    CHECK(milector_path_join(f3, sizeof f3, base, "codigo_3.txt") ==
          MILECTOR_OK);
    CHECK(write_text(f1, "Primero.\n") == 0);
    CHECK(write_text(f2, "Segundo.\n") == 0);
    CHECK(write_text(f3, "Tercero.\n") == 0);

    milector_book b1;
    milector_book b2;
    CHECK(milector_library_import(&library, f1, &b1) == MILECTOR_OK);
    CHECK(b1.code == 1);
    CHECK(milector_library_import(&library, f2, &b2) == MILECTOR_OK);
    CHECK(b2.code == 2);

    CHECK(milector_library_remove(&library, b1.id) == MILECTOR_OK);

    milector_book b3;
    CHECK(milector_library_import(&library, f3, &b3) == MILECTOR_OK);
    CHECK(b3.code == 1);

    milector_book fetched;
    CHECK(milector_library_get_by_code(&library, 1, &fetched) == MILECTOR_OK);
    CHECK(strcmp(fetched.id, b3.id) == 0);

    milector_library_close(&library);
    remove(f1);
    remove(f2);
    remove(f3);
}

int main(int argc, char **argv)
{
    const char *base = (argc > 1) ? argv[1] : ".";
    const char *fixtures = (argc > 2) ? argv[2] : ".";

    test_full_cycle(base, fixtures);
    test_restore_missing(base);
    test_import_size_limit(base);
    test_directory_import(base);
    test_force_import(base);
    test_inbox_dir(base);
    test_reusable_code(base);

    if (failures == 0)
    {
        printf("Integracion: todas las pruebas pasaron.\n");
        return 0;
    }
    fprintf(stderr, "Integracion: %d prueba(s) fallaron.\n", failures);
    return 1;
}
