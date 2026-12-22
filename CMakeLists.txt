cmake_minimum_required(VERSION 3.20)

project(MiLectorC VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 23)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Tipo de compilacion" FORCE)
endif()

# Biblioteca de SQLite (amalgamacion). Se compila como C11 para no depender
# de caracteristicas de C23 en codigo de terceros.
add_library(sqlite3_amalg STATIC third_party/sqlite/sqlite3.c)
set_target_properties(sqlite3_amalg PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
)
target_include_directories(sqlite3_amalg PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite)

find_package(Threads REQUIRED)

# Nucleo: errores, rutas, modelos y persistencia.
add_library(milector_core STATIC
    src/common/error.c
    src/common/format.c
    src/common/hash.c
    src/common/paths.c
    src/common/strbuf.c
    src/core/book.c
    src/core/library.c
    src/core/progress.c
    src/import/importer.c
    src/readers/common/html_text.c
    src/readers/common/inflate.c
    src/readers/common/text_layout.c
    src/readers/common/text_source.c
    src/readers/common/unzip.c
    src/readers/docx/docx.c
    src/readers/epub/epub.c
    src/readers/html/html.c
    src/readers/markdown/markdown.c
    src/readers/odt/odt.c
    src/readers/pdf/pdf.c
    src/readers/rtf/rtf.c
    src/readers/txt/txt_reader.c
    src/storage/database.c
    src/terminal/pager.c
    src/terminal/terminal.c
    src/tui/tui.c
)

target_include_directories(milector_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(milector_core PUBLIC sqlite3_amalg Threads::Threads)

if(WIN32)
    target_sources(milector_core PRIVATE src/platform/windows/paths_win.c)
else()
    target_sources(milector_core PRIVATE src/platform/posix/paths_posix.c)
    target_link_libraries(milector_core PUBLIC m ${CMAKE_DL_LIBS})
endif()

if(MSVC)
    target_compile_options(milector_core PRIVATE /W4)
else()
    target_compile_options(milector_core PRIVATE -Wall -Wextra)
endif()

# CLI.
add_executable(milector src/app/main.c)
target_link_libraries(milector PRIVATE milector_core)

# TUI independiente (comparte el mismo nucleo).
add_executable(milector-tui src/tui/main_tui.c)
target_link_libraries(milector-tui PRIVATE milector_core)

# Pruebas.
enable_testing()

add_executable(test_core tests/unit/test_core.c)
target_link_libraries(test_core PRIVATE milector_core)
add_test(NAME core COMMAND test_core ${CMAKE_CURRENT_BINARY_DIR}
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
set_tests_properties(core PROPERTIES LABELS "unit")

add_executable(test_integration tests/integration/test_integration.c)
target_link_libraries(test_integration PRIVATE milector_core)
add_test(NAME integration COMMAND test_integration ${CMAKE_CURRENT_BINARY_DIR}
         ${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures)
set_tests_properties(integration PROPERTIES LABELS "integration")

add_executable(milector_benchmark tests/performance/benchmark.c)
target_link_libraries(milector_benchmark PRIVATE milector_core)
add_test(NAME performance COMMAND milector_benchmark ${CMAKE_CURRENT_BINARY_DIR})
set_tests_properties(performance PROPERTIES LABELS "performance")

# Sanitizadores opcionales (AddressSanitizer + UndefinedBehaviorSanitizer).
option(MILECTOR_ENABLE_SANITIZERS
       "Compila con AddressSanitizer y UndefinedBehaviorSanitizer" OFF)
if(MILECTOR_ENABLE_SANITIZERS AND NOT MSVC)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer)
    add_link_options(-fsanitize=address,undefined)
endif()

# Instalacion y empaquetado.
install(TARGETS milector milector-tui RUNTIME DESTINATION bin)
install(FILES SDD.md DESTINATION share/doc/milector)
install(DIRECTORY docs/ DESTINATION share/doc/milector)

set(CPACK_PACKAGE_NAME "MiLectorC")
set(CPACK_PACKAGE_VENDOR "MiLectorC")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
    "Lector de libros y documentos offline escrito en C23")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_CONTACT "MiLectorC")
if(WIN32)
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ;DEB")
endif()
include(CPack)
