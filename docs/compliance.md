# Informe de cumplimiento del SDD

Revisión del estado de MiLectorC frente al *Software Design Document*
(SDD.md). Marcas: **Cumple**, **Parcial** (con nota) o **Pendiente**
(limitación conocida).

## 1–4. Visión, requisitos, formatos y arquitectura

| Área | Estado | Notas |
|---|---|---|
| 1. Visión y filosofía | Cumple | Núcleo común, interfaces consumidoras, offline |
| 4.1 Capas (interfaces/servicios/motores/persistencia) | Cumple | `app`,`tui` → `core`/`import`/`storage` → `readers` → SQLite/plataforma |
| 4.3 Ejecutables `milector` y `milector-tui` | Cumple | Ambos enlazan el mismo núcleo |
| 3. Compatibilidad de formatos | Mayormente | TXT/CSV, MD, EPUB, PDF, HTML, DOCX, ODT, RTF (ver `formats.md`) |

## 2. Requisitos funcionales

| RF | Estado | Detalle |
|---|---|---|
| RF-01 Biblioteca | Mayormente | Importar/listar/buscar (título, autor, archivo), ordenar (título, autor, importación, última lectura, estado), filtrar por formato/estado, colecciones, favoritos, ficha con tamaño (`show`), eliminar sin tocar el original |
| RF-01 Etiquetas | Pendiente | El modelo de datos del SDD (sección 7) no define etiquetas; los marcadores admiten `label` |
| RF-02 Importación | Cumple | Valida existencia, detecta formato por contenido, límite de tamaño configurable, id interno, duplicados por hash+tamaño, copia temporal, verificación de integridad, movimiento atómico, transacción, limpieza de temporales |
| RF-03 Lectura | Mayormente | Abrir, adelante/atrás, paginación adaptativa, ancho/alto, saltar capítulo/página, progreso, marcadores, reanudar, salir conservando progreso |
| RF-03 Tipografía | Parcial | Depende de la terminal; la aplicación no la controla |
| RF-04 Progreso | Cumple | Estado, posición, porcentaje, última apertura, sesiones (`reading_sessions`) y tiempo acumulado |
| RF-05 Marcadores y notas | Cumple | `bookmarks` (+`label`) y `annotations` (`note`); CLI y tecla `b` durante la lectura |
| RF-06 Offline | Cumple | Sin red, cuentas ni telemetría |

## 6. Tecnologías y dependencias

- C23, CMake, CTest, CI Windows/Linux: **Cumple**.
- SQLite: foráneas ON, consultas preparadas, transacciones, migraciones
  versionadas (v1, v2), índices, WAL, `synchronous = NORMAL`, API de backup:
  **Cumple**.
- Dependencias de lectura: motores propios sin dependencias externas; PDF sin
  PDFium/MuPDF (decisión a validar, sección 15): **Parcial**.

## 7. Diseño de la base de datos

Esquema v1 idéntico al SDD; v2 añade índices. Todas las tablas y relaciones
presentes: **Cumple**.

## 8. Sistema de lectura y adaptación

Separación contenido/presentación, paginación adaptativa con recálculo, UTF-8
(ancho por columnas, LF/CRLF), posiciones lógicas por formato: **Cumple**.

## 9. Seguridad e integridad

| Medida | Estado |
|---|---|
| Consultas parametrizadas | Cumple |
| Validación de rutas (sin traversal) | Cumple (`milector_path_is_safe`) |
| Importación temporal y movimiento atómico | Cumple |
| Límites de tamaño y expansión | Cumple (import env-config, ZIP 256 MiB, PDF 64 MiB) |
| Validación de ZIP/XML/contenedores | Parcial (estructura ZIP validada; sin validación XML estricta) |
| Manejo de errores y liberación de recursos | Cumple |
| No ejecutar contenido / sin extracción fuera del directorio | Cumple |

## 10. Rendimiento

Lectura incremental por ventanas, sin cargar la biblioteca completa,
consultas en streaming, importación por bloques, índice y persistencia del
progreso: **Cumple**. Medición reproducible: `tests/performance/benchmark.c`.
Caché de tamaño limitado: **Pendiente** (no hay caché implementada; se lee del
archivo o de un buffer acotado).

## 11. Pruebas y calidad

| Herramienta | Estado |
|---|---|
| Unitarias (`test_core`) | Cumple |
| Integración (`test_integration`) | Cumple |
| Rendimiento (`milector_benchmark`) | Cumple |
| Fixtures de formato | Cumple (`tests/fixtures`, regenerables) |
| CTest | Cumple |
| Sanitizadores | Cumple (opción `MILECTOR_ENABLE_SANITIZERS`) |
| Pruebas de memoria | Cumple (ASan) |
| Análisis estático | Pendiente (no configurado) |
| CI Windows y Linux | Cumple (`.github/workflows/ci.yml`) |

## 12. Roadmap

| Fase | Estado |
|---|---|
| 1 Fundamentos | Cumple |
| 2 Biblioteca e importación | Cumple |
| 3 Lector TXT | Cumple |
| 4 CLI y TUI | Cumple |
| 5 EPUB y Markdown | Cumple |
| 6 PDF y otros formatos | Cumple (PDF propio + HTML/DOCX/ODT/RTF; limitaciones documentadas) |
| 7 Calidad y distribución | Cumple (backups, pruebas ampliadas, empaquetado, documentación) |

## 13. Criterios de aceptación del MVP

Compilar en Windows y Linux, operar offline, importar, SQLite, copia
administrada, listar/buscar, leer TXT, adaptar texto, navegar, restaurar
progreso, manejar errores y pruebas automatizadas: **Cumple**.

## 14. Fuera del alcance

No implementado deliberadamente (nube, cuentas, DRM, OCR, GUI, conversión
universal, plugins, edición del contenido): **Cumple**.

## 15. Decisiones técnicas pendientes

- Versiones mínimas de compilador: se documentan como requisitos (GCC 14+ /
  Clang 18+); falta fijarlas tras validación real.
- Distribución de SQLite: **resuelto** (amalgamación en `third_party/sqlite`).
- ZIP/XML para EPUB: **resuelto** (implementación propia en `common/`).
- Motor PDF y licencia: **pendiente** (se usa motor propio; evaluar PDFium/MuPDF).
- Estrategia Unicode/anchura: implementada con anchura por codepoint; falta
  cobertura completa de tablas East Asian Width.
- Política de duplicados/hash: **resuelto** (FNV-1a + tamaño).
- Importación ante errores: **resuelto**.
- Objetivos cuantitativos: mediciones disponibles en el benchmark; sin umbrales
  fijados (según el propio SDD).

## Desviaciones de la estructura de carpetas (sección 5.1)

- El CLI reside en `src/app/` (el SDD nombra además `src/cli/`, que no se usa).
- `SDD.md` está en la raíz del repositorio en lugar de `docs/SDD.md`
  (el paquete lo instala en `share/doc/milector/`).
- Se añadieron `src/readers/docx|odt|rtf` (permitido: módulos nuevos).

## Opcionales no implementados

- CSV como representación tabular (se lee como texto).
- CBZ/CBR e imágenes.
- FB2 (detectado, sin motor de lectura propio).
