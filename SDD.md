# MiLectorC
## Software Design Document (SDD)

**Versión:** 1.0 — Diseño inicial  
**Estado:** Propuesto  
**Lenguaje:** C23  
**Base de datos:** SQLite  
**Plataformas:** Windows y Linux  
**Interfaz:** CLI + TUI de consola  
**Conectividad:** 100 % offline para las funciones principales  
**Licencia:** GPL-3.0

---

## 1. Visión general

### 1.1. Objetivo

MiLectorC es una aplicación de consola desarrollada en C23 que permite crear y administrar una biblioteca personal local, importar documentos, leer su contenido, organizar colecciones y conservar el progreso de lectura.

El proyecto prioriza:

- Bajo consumo de RAM y almacenamiento.
- Portabilidad entre Windows y Linux.
- Independencia de servicios externos.
- Persistencia de datos mediante SQLite.
- Arquitectura modular y extensible.
- Código mantenible, documentado y testeable.
- Compatibilidad con distintos formatos de documentos.
- Accesibilidad mediante teclado y terminal.

### 1.2. Filosofía del proyecto

MiLectorC debe ser un lector de libros y documentos, no solamente un visor de archivos de texto.

La aplicación tendrá un núcleo común que gestionará la biblioteca y la lectura. Las interfaces de consola consumirán ese núcleo sin duplicar la lógica de negocio.

El contenido original de los documentos se conservará en la biblioteca administrada por el usuario. La aplicación no modificará los archivos importados para adaptar su presentación.

### 1.3. Alcance

La aplicación permitirá:

1. Importar documentos desde rutas locales.
2. Copiar documentos a una biblioteca administrada por MiLectorC.
3. Organizar libros mediante metadatos, etiquetas y colecciones.
4. Buscar, filtrar y ordenar la biblioteca.
5. Leer documentos desde la consola.
6. Adaptar el texto al ancho y alto disponibles en la terminal.
7. Navegar por páginas, capítulos y secciones según el formato.
8. Guardar automáticamente la posición de lectura.
9. Crear marcadores y notas.
10. Consultar estadísticas de lectura.
11. Exportar metadatos y realizar copias de seguridad.
12. Trabajar completamente offline.

---

## 2. Requisitos funcionales

### RF-01. Biblioteca personal

El usuario podrá:

- Importar uno o varios archivos.
- Consultar todos los documentos importados.
- Buscar por título, autor, nombre de archivo o etiqueta.
- Ordenar por título, autor, fecha de importación y última lectura.
- Filtrar por formato y estado de lectura.
- Crear colecciones personalizadas.
- Marcar documentos como favoritos.
- Consultar información y tamaño de cada archivo.
- Eliminar libros de la biblioteca sin borrar accidentalmente el archivo original de origen.

### RF-02. Importación de documentos

La importación deberá:

1. Validar que el archivo exista y sea accesible.
2. Identificar su formato mediante contenido y estructura, no solamente por extensión.
3. Comprobar límites de tamaño y errores de lectura.
4. Calcular un identificador interno.
5. Detectar duplicados cuando sea posible.
6. Copiar el archivo a un directorio temporal dentro de la biblioteca.
7. Validar la copia y extraer metadatos.
8. Mover el archivo a su ubicación definitiva.
9. Registrar la operación en SQLite mediante una transacción.
10. Limpiar archivos temporales si ocurre un error.

Una importación fallida no deberá dejar documentos incompletos visibles en la biblioteca.

### RF-03. Lectura por consola

El lector permitirá:

- Abrir un documento desde la biblioteca.
- Avanzar y retroceder por páginas o bloques.
- Leer mediante paginación o desplazamiento continuo.
- Ajustar márgenes y ancho de lectura.
- Ajustar la tipografía cuando la terminal lo permita.
- Saltar a un capítulo o página cuando el formato lo admita.
- Consultar el progreso.
- Crear y recuperar marcadores.
- Continuar automáticamente desde la última posición guardada.
- Salir sin perder el progreso previamente confirmado.

El sistema de paginación será independiente del formato original. En EPUB y TXT, las páginas se calcularán según las dimensiones de la terminal; en PDF, se respetarán las páginas del documento.

### RF-04. Progreso de lectura

Cada documento podrá mantener:

- Estado: pendiente, en curso o terminado.
- Posición actual.
- Porcentaje estimado de avance.
- Última fecha de lectura.
- Tiempo acumulado de lectura.
- Historial de sesiones.

El progreso deberá conservarse aunque el usuario cierre la aplicación o reinicie el equipo.

### RF-05. Marcadores y notas

El usuario podrá guardar ubicaciones, asignarles nombres y añadir notas.

La ubicación se almacenará en un formato independiente de la interfaz. Para EPUB podrá identificar capítulo y posición dentro del contenido; para PDF podrá identificar página y posición opcional; para TXT podrá representar una posición lógica dentro del texto.

### RF-06. Operación offline

Las operaciones de biblioteca y lectura no dependerán de Internet.

No habrá cuentas obligatorias, telemetría remota ni sincronización en la nube en la versión inicial.

---

## 3. Compatibilidad con formatos

MiLectorC utilizará un sistema de lectores independientes.

| Formato | Prioridad | Método |
|---|---|---|
| TXT | MVP | Lectura directa y paginación adaptativa |
| Markdown | MVP ampliado | Parser y representación textual |
| EPUB | Alta | ZIP, XML, OPF, navegación y capítulos XHTML |
| PDF | Alta | Biblioteca especializada de renderizado y extracción |
| HTML | Media | Parser HTML y extracción de contenido legible |
| DOCX | Media | ZIP, XML y extracción de párrafos |
| RTF | Media | Parser de texto enriquecido |
| ODT | Media | ZIP, XML y extracción de contenido |
| FB2 | Media | Parser XML |
| CSV | Opcional | Representación tabular en consola |
| CBZ / CBR | Opcional | Archivo comprimido de imágenes |
| Imágenes | Opcional | Visor textual alternativo o visor de terminal compatible |
| Archivos desconocidos | Básica | Almacenamiento, metadatos y diagnóstico; no necesariamente legibles |

La arquitectura admitirá nuevos lectores sin modificar la lógica central de la biblioteca.

**Limitación deliberada:** ningún lector puede interpretar fielmente cualquier formato sin un parser adecuado. Los formatos binarios, documentos cifrados, libros con DRM, archivos corruptos y PDF escaneados pueden requerir componentes específicos. El OCR no forma parte del MVP.

---

## 4. Arquitectura del sistema

### 4.1. Principio arquitectónico

La aplicación se dividirá en cuatro capas:

1. **Interfaces:** comandos CLI y terminal interactiva TUI.
2. **Servicios:** importación, biblioteca, lectura, búsqueda y estadísticas.
3. **Motores de documentos:** módulos especializados por formato.
4. **Persistencia y sistema:** SQLite, archivos locales, caché y operaciones de plataforma.

Ninguna interfaz podrá acceder directamente a las tablas SQLite ni implementar reglas de negocio por su cuenta.

### 4.2. Diagrama conceptual

    ┌──────────────────────────────────┐
    │          Interfaces              │
    │       CLI          TUI           │
    └────────────────┬─────────────────┘
                     │
    ┌────────────────▼─────────────────┐
    │       Servicios de aplicación    │
    │ Biblioteca · Importación · Lectura│
    │ Búsqueda · Progreso · Estadísticas│
    └──────────┬──────────────┬─────────┘
               │              │
    ┌──────────▼────────┐  ┌──▼────────────────┐
    │ Motores de lectura│  │ Repositorios       │
    │ TXT · EPUB · PDF  │  │ SQLite             │
    │ MD · HTML · DOCX  │  │ Metadatos y estado │
    └──────────┬────────┘  └──┬────────────────┘
               │              │
    ┌──────────▼──────────────▼─────────┐
    │       Almacenamiento local        │
    │ Archivos · Portadas · Caché       │
    └───────────────────────────────────┘

### 4.3. Independencia de interfaces

Los ejecutables iniciales serán:

- `m ilector` — nombre conceptual del ejecutable: `m ilector` no se utilizará literalmente; el nombre definitivo será `m ilector` solo si se desea separar las palabras. Preferentemente se utilizará `milector`.
- `milector` — CLI para comandos y automatización.
- `milector-tui` — terminal interactiva.

Ambos utilizarán la misma biblioteca interna compilada.

Ejemplos:

    milector list
    milector search "Tolkien"
    milector import "./libro.epub"
    milector read <book-id>
    milector progress
    milector-tui

---

## 5. Estructura de carpetas

### 5.1. Repositorio de código fuente

    MiLectorC/
    ├── CMakeLists.txt
    ├── CMakePresets.json
    ├── README.md
    ├── LICENSE
    ├── .gitignore
    ├── docs/
    │   ├── SDD.md
    │   ├── architecture.md
    │   ├── formats.md
    │   ├── database.md
    │   └── contributing.md
    ├── include/
    │   └── milector/
    │       ├── book.h
    │       ├── library.h
    │       ├── importer.h
    │       ├── reader.h
    │       ├── text_layout.h
    │       ├── progress.h
    │       └── error.h
    ├── src/
    │   ├── app/
    │   ├── core/
    │   ├── storage/
    │   ├── import/
    │   ├── readers/
    │   │   ├── txt/
    │   │   ├── markdown/
    │   │   ├── epub/
    │   │   ├── pdf/
    │   │   ├── html/
    │   │   └── common/
    │   ├── terminal/
    │   ├── cli/
    │   ├── tui/
    │   ├── platform/
    │   │   ├── windows/
    │   │   └── posix/
    │   └── common/
    ├── tests/
    │   ├── unit/
    │   ├── integration/
    │   ├── fixtures/
    │   └── performance/
    ├── scripts/
    ├── packaging/
    │   ├── windows/
    │   └── linux/
    └── third_party/

Los directorios de formatos que todavía no estén implementados podrán permanecer vacíos o añadirse cuando se inicie cada módulo.

### 5.2. Datos del usuario

Los datos se almacenarán fuera del repositorio y de la carpeta de instalación.

Windows:

    %LOCALAPPDATA%\MiLectorC\

Linux:

    $XDG_DATA_HOME/milector/
    Por defecto: ~/.local/share/milector/

Configuración:

    Windows: %APPDATA%\MiLectorC\
    Linux:   $XDG_CONFIG_HOME/milector/

Estructura:

    milector/
    ├── library.sqlite3
    ├── books/
    │   ├── 0a/
    │   └── 7f/
    ├── covers/
    ├── cache/
    ├── backups/
    ├── logs/
    └── tmp/

Los directorios de usuario no se incluirán en Git.

---

## 6. Tecnologías y dependencias

### 6.1. Lenguaje

C23 será el estándar objetivo.

Se utilizarán:

- Tipos explícitos y conversiones controladas.
- `enum` y estructuras para modelar estados y resultados.
- Funciones pequeñas con responsabilidades únicas.
- Gestión de recursos mediante funciones de inicialización y liberación.
- Comprobaciones de errores en todas las operaciones de archivos y memoria.
- Bibliotecas estándar siempre que sean suficientes.

Las características específicas de C23 se utilizarán únicamente cuando los compiladores objetivo las soporten de forma consistente. No se dependerá de características experimentales.

### 6.2. Compilación

- CMake como sistema de construcción.
- GCC y Clang en Linux.
- MSVC o GCC/MinGW en Windows.
- CTest para ejecutar pruebas.
- CI para compilar en Windows y Linux.

Se fijarán versiones mínimas de compiladores después de validar la implementación real de C23 y sus bibliotecas estándar.

### 6.3. SQLite

Se utilizará SQLite como base de datos embebida.

Preferencias:

- Claves foráneas habilitadas.
- Consultas preparadas.
- Transacciones para operaciones compuestas.
- Migraciones de esquema versionadas.
- Índices para búsquedas frecuentes.
- WAL cuando resulte conveniente para el acceso concurrente.
- Copias de seguridad mediante la API de backup de SQLite.

Se evitará almacenar el contenido completo de cada libro como BLOB en la base de datos. Los documentos permanecerán como archivos independientes.

### 6.4. Dependencias de lectura

La implementación será incremental.

- TXT: biblioteca estándar de C.
- Markdown: parser dedicado cuando sea necesario.
- EPUB: biblioteca ZIP y parser XML.
- PDF: biblioteca especializada, por ejemplo PDFium o MuPDF, tras revisar integración, distribución y licencias.
- TUI: inicialmente una interfaz ANSI sencilla; posteriormente podrá evaluarse una biblioteca como FTXUI, si el proyecto acepta esa dependencia de C++.

La primera versión no incluirá dependencias innecesarias para formatos todavía no implementados.

---

## 7. Diseño de la base de datos

La base de datos se llamará `library.sqlite3`.

Todas las tablas utilizarán claves primarias explícitas. Las relaciones se protegerán con claves foráneas y las eliminaciones en cascada se reservarán para datos dependientes, nunca para los archivos físicos.

### 7.1. Tabla `books`

Representa cada documento importado.

Campos principales:

- `id`: identificador interno único.
- `title`: título.
- `author`: autor.
- `description`: descripción opcional.
- `format`: formato identificado.
- `relative_path`: ruta relativa dentro de la biblioteca.
- `original_name`: nombre original del archivo.
- `file_size`: tamaño en bytes.
- `file_hash`: hash opcional para detectar duplicados.
- `language`: idioma cuando pueda identificarse.
- `imported_at`: fecha de importación.
- `last_opened_at`: última apertura.
- `status`: estado de lectura.
- `is_favorite`: favorito.

### 7.2. Tabla `reading_progress`

Almacena el progreso independiente de la interfaz.

- `book_id`: libro relacionado.
- `location`: ubicación serializada por el lector del formato.
- `progress_ratio`: porcentaje estimado entre 0 y 1.
- `reading_mode`: paginado o desplazamiento.
- `updated_at`: última actualización.

### 7.3. Tabla `bookmarks`

Almacena marcadores y etiquetas opcionales.

- `id`
- `book_id`
- `location`
- `label`
- `created_at`

### 7.4. Tabla `annotations`

Almacena notas y resaltados.

- `id`
- `book_id`
- `location_start`
- `location_end`
- `selected_text`
- `note`
- `created_at`
- `updated_at`

### 7.5. Tabla `collections`

Representa colecciones creadas por el usuario.

- `id`
- `name`
- `description`
- `created_at`

La tabla `book_collections` implementará la relación muchos a muchos entre documentos y colecciones.

### 7.6. Tabla `reading_sessions`

Registra las sesiones de lectura para estadísticas.

- `id`
- `book_id`
- `started_at`
- `duration_seconds`

Las estadísticas no deberán interferir con la lectura si la tabla está vacía o no se consulta.

### 7.7. SQL inicial

    PRAGMA foreign_keys = ON;

    CREATE TABLE books (
        id TEXT PRIMARY KEY,
        title TEXT NOT NULL,
        author TEXT,
        description TEXT,
        format TEXT NOT NULL,
        relative_path TEXT NOT NULL UNIQUE,
        original_name TEXT NOT NULL,
        file_size INTEGER NOT NULL DEFAULT 0,
        file_hash TEXT,
        language TEXT,
        imported_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
        last_opened_at TEXT,
        status TEXT NOT NULL DEFAULT 'unread'
            CHECK (status IN ('unread', 'reading', 'finished')),
        is_favorite INTEGER NOT NULL DEFAULT 0
            CHECK (is_favorite IN (0, 1))
    );

    CREATE INDEX idx_books_title
        ON books(title COLLATE NOCASE);

    CREATE INDEX idx_books_author
        ON books(author COLLATE NOCASE);

    CREATE INDEX idx_books_status
        ON books(status);

    CREATE TABLE reading_progress (
        book_id TEXT PRIMARY KEY
            REFERENCES books(id) ON DELETE CASCADE,
        location TEXT,
        progress_ratio REAL NOT NULL DEFAULT 0
            CHECK (progress_ratio BETWEEN 0 AND 1),
        reading_mode TEXT NOT NULL DEFAULT 'scroll'
            CHECK (reading_mode IN ('scroll', 'paged')),
        updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
    );

    CREATE TABLE bookmarks (
        id INTEGER PRIMARY KEY,
        book_id TEXT NOT NULL
            REFERENCES books(id) ON DELETE CASCADE,
        location TEXT NOT NULL,
        label TEXT,
        created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
    );

    CREATE TABLE annotations (
        id INTEGER PRIMARY KEY,
        book_id TEXT NOT NULL
            REFERENCES books(id) ON DELETE CASCADE,
        location_start TEXT NOT NULL,
        location_end TEXT,
        selected_text TEXT,
        note TEXT,
        created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP,
        updated_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
    );

    CREATE TABLE collections (
        id INTEGER PRIMARY KEY,
        name TEXT NOT NULL UNIQUE,
        description TEXT,
        created_at TEXT NOT NULL DEFAULT CURRENT_TIMESTAMP
    );

    CREATE TABLE book_collections (
        book_id TEXT NOT NULL
            REFERENCES books(id) ON DELETE CASCADE,
        collection_id INTEGER NOT NULL
            REFERENCES collections(id) ON DELETE CASCADE,
        PRIMARY KEY (book_id, collection_id)
    );

    CREATE TABLE reading_sessions (
        id INTEGER PRIMARY KEY,
        book_id TEXT NOT NULL
            REFERENCES books(id) ON DELETE CASCADE,
        started_at TEXT NOT NULL,
        duration_seconds INTEGER NOT NULL DEFAULT 0
            CHECK (duration_seconds >= 0)
    );

El esquema deberá aplicarse mediante migraciones. No se utilizará este SQL como una recreación destructiva de la base de datos en cada inicio.

---

## 8. Sistema de lectura y adaptación de texto

### 8.1. Separación entre contenido y presentación

El motor de cada formato proporcionará bloques de contenido o posiciones lógicas. El sistema de presentación decidirá cómo mostrarlos en la terminal.

La capa de presentación no modificará los archivos originales.

### 8.2. Paginación adaptativa

La terminal proporcionará sus dimensiones:

- Filas disponibles.
- Columnas disponibles.
- Espacio reservado para encabezados y controles.
- Márgenes de lectura.

El motor calculará el ancho de cada línea y la cantidad de líneas visibles por página.

Cuando cambie el tamaño de la terminal, la distribución del texto se recalculará sin alterar la posición lógica de lectura.

### 8.3. UTF-8

El lector deberá contemplar:

- Tildes y caracteres españoles.
- Caracteres multibyte.
- Símbolos Unicode.
- Saltos de línea LF y CRLF.
- Archivos con codificaciones no UTF-8 mediante detección o selección explícita.

No se calculará el ancho visual contando bytes. Se utilizará un sistema que considere la cantidad de columnas que ocupa cada carácter en la terminal.

### 8.4. Posición de lectura

La posición se guardará mediante identificadores lógicos:

- TXT: desplazamiento o posición de contenido.
- EPUB: capítulo y ubicación dentro del capítulo.
- PDF: página y posición opcional.
- Markdown: sección y posición dentro del documento.

La paginación visible se recalculará en función del terminal; el progreso no dependerá de que el usuario tenga siempre las mismas dimensiones de pantalla.

---

## 9. Seguridad e integridad

MiLectorC trabajará con documentos locales, pero deberá protegerse de archivos malformados o maliciosos.

Medidas obligatorias:

1. Consultas SQLite parametrizadas.
2. Validación de rutas para impedir traversal fuera de la biblioteca.
3. Importación temporal y movimiento atómico cuando sea posible.
4. Límites configurables de tamaño y expansión de archivos comprimidos.
5. Validación de ZIP, XML y otros contenedores antes de procesarlos.
6. Manejo correcto de errores y liberación de recursos.
7. Prohibición de ejecutar contenido de documentos.
8. Ninguna extracción automática fuera del directorio controlado.
9. Protección frente a desbordamientos aritméticos al calcular tamaños y posiciones.
10. Copias de seguridad consistentes de la base de datos.

La eliminación de un libro de la biblioteca no borrará el archivo original desde el que se importó. El archivo administrado por MiLectorC se eliminará solamente cuando el usuario confirme una operación de eliminación definitiva.

---

## 10. Rendimiento y consumo de recursos

El rendimiento se tratará como un requisito verificable.

Principios:

- Lectura incremental de archivos grandes.
- No cargar toda la biblioteca en memoria.
- Consultas paginadas en la base de datos.
- Caché de tamaño limitado.
- Procesamiento de importaciones por bloques.
- Liberación de buffers cuando dejan de utilizarse.
- Ausencia de procesos de fondo innecesarios.
- Índices para búsquedas habituales.
- Persistencia del progreso con una frecuencia razonable.

Se medirán el tiempo de inicio, la memoria en reposo, la lectura de documentos grandes y la navegación por bibliotecas con miles de registros.

No se establecerán objetivos numéricos de RAM hasta contar con una compilación funcional y mediciones reproducibles.

---

## 11. Pruebas y calidad

### Pruebas unitarias

- Identificación de formatos.
- Normalización de rutas.
- Adaptación de texto.
- Conversión de posiciones.
- Cálculo de progreso.
- Gestión de errores.

### Pruebas de integración

- Importación y eliminación de libros.
- Persistencia SQLite.
- Restauración del progreso.
- Detección de duplicados.
- Recuperación ante importaciones interrumpidas.
- Copias de seguridad y restauración.

### Pruebas de formatos

- Archivos vacíos.
- Archivos muy grandes.
- EPUB sin índice.
- EPUB con XML malformado.
- PDF sin texto seleccionable.
- Archivos con nombres Unicode.
- Texto UTF-8 con tildes y emojis.
- Archivos con extensión incorrecta.
- Archivos comprimidos con tamaños de expansión excesivos.

### Herramientas

- CTest.
- Sanitizadores compatibles con el compilador.
- Análisis estático.
- Pruebas de memoria.
- Integración continua en Windows y Linux.

---

## 12. Roadmap de desarrollo

### Fase 1 — Fundamentos

- Configurar CMake y C23.
- Integrar SQLite.
- Crear el sistema de rutas.
- Implementar migraciones.
- Definir modelos y errores.
- Crear las primeras pruebas.

**Resultado:** núcleo compilable con persistencia.

### Fase 2 — Biblioteca e importación

- Importar archivos.
- Copiar documentos a la biblioteca administrada.
- Registrar metadatos.
- Listar, buscar y eliminar documentos.
- Detectar duplicados.

**Resultado:** biblioteca personal offline funcional.

### Fase 3 — Lector TXT

- Abrir documentos.
- Leer de forma incremental.
- Ajustar texto a la terminal.
- Implementar paginación.
- Guardar y recuperar el progreso.
- Añadir navegación anterior y siguiente.

**Resultado:** primer lector completamente utilizable.

### Fase 4 — CLI y TUI

- Añadir comandos para administrar la biblioteca.
- Crear menú interactivo.
- Navegar por documentos y colecciones.
- Añadir búsqueda y selección por teclado.

**Resultado:** experiencia de consola completa.

### Fase 5 — EPUB y Markdown

- Analizar contenedores EPUB.
- Extraer metadatos y capítulos.
- Implementar navegación por índice.
- Renderizar contenido textual.
- Incorporar un parser Markdown.

**Resultado:** soporte para libros electrónicos refluibles.

### Fase 6 — PDF y otros formatos

- Integrar un motor PDF.
- Implementar extracción de texto y navegación por páginas.
- Evaluar HTML, DOCX, RTF y ODT.
- Documentar limitaciones de compatibilidad.

**Resultado:** compatibilidad ampliada mediante módulos independientes.

### Fase 7 — Calidad y distribución

- Optimizar el consumo.
- Ampliar las pruebas.
- Añadir copias de seguridad.
- Crear paquetes para Windows y Linux.
- Documentar instalación, uso y recuperación de datos.

**Resultado:** versión 1.0 distribuible.

---

## 13. Criterios de aceptación del MVP

La primera versión se considerará funcional cuando:

- Compile en Windows y Linux.
- Funcione sin conexión a Internet.
- Permita importar documentos locales.
- Guarde la biblioteca en SQLite.
- Mantenga una copia administrada del archivo.
- Permita listar y buscar documentos.
- Abra y lea archivos TXT.
- Adapte el texto al tamaño de la terminal.
- Permita avanzar y retroceder.
- Guarde el progreso y lo restaure al volver a abrir un libro.
- Maneje errores sin perder la integridad de la biblioteca.
- Disponga de pruebas automatizadas para las operaciones principales.

EPUB y PDF se incorporarán después de estabilizar el núcleo y el lector TXT.

---

## 14. Fuera del alcance inicial

No se implementarán en el MVP:

- Sincronización en la nube.
- Cuentas de usuario.
- Servidores remotos.
- DRM.
- OCR.
- Conversión universal entre formatos.
- Interfaz gráfica.
- Sistema de plugins dinámicos.
- Edición del contenido original de los libros.

La arquitectura permitirá incorporar nuevas funciones en versiones posteriores.

---

## 15. Decisiones técnicas pendientes

Antes de cerrar la implementación, se deberán validar:

1. Versión mínima de GCC, Clang y MSVC compatible con el C23 utilizado.
2. Distribución de SQLite y elección entre biblioteca del sistema o amalgamación.
3. Biblioteca ZIP y parser XML para EPUB.
4. Motor PDF y condiciones de licencia.
5. Estrategia de Unicode y detección de ancho visual en terminales.
6. Política de detección de duplicados y cálculo de hashes.
7. Comportamiento exacto de la importación ante errores.
8. Objetivos cuantitativos de rendimiento tras obtener mediciones iniciales.

Estas decisiones no deberán bloquear el desarrollo del núcleo y del lector TXT.

---

## 16. Principio rector

MiLectorC debe ser un programa pequeño, local y fiable.

La biblioteca, la base de datos y el progreso de lectura serán independientes de los motores de documentos y de la interfaz. Así, incorporar EPUB, PDF u otros formatos no obligará a reescribir el núcleo ni a comprometer el funcionamiento offline.

**Primero se construye una biblioteca sólida; después, un lector excelente; finalmente, se amplía la compatibilidad sin perder simplicidad ni rendimiento.**
