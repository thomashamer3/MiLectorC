# Compatibilidad de formatos y limitaciones

MiLectorC usa un motor independiente por formato. Todos comparten el
extractor de marcado `src/readers/common/html_text.c` cuando el documento
envuelve HTML o XML, y el lector de contenedores ZIP
`src/readers/common/unzip.c` (+ `inflate.c`) para EPUB, DOCX y ODT.

## Resumen

| Formato | Detección | Extracción | Navegación |
|---|---|---|---|
| TXT / CSV | Contenido textual | Directa | Offset / paginación |
| Markdown | Extensión / texto | Parser a texto plano | Offset |
| EPUB | ZIP + OPF | XHTML → texto por capítulos | Capítulos |
| PDF | Firma `%PDF-` | Objetos y flujos de contenido | Páginas |
| HTML / XHTML | Marcado | Etiquetas → texto | Offset |
| DOCX | ZIP (`word/`) | `word/document.xml` | Offset |
| ODT | ZIP (`content.xml`) | `content.xml` | Offset |
| RTF | `{\rtf` | Palabras de control → texto | Offset |

## Limitaciones conocidas

### PDF

El motor es propio y **no renderiza**; extrae texto. Admite:

- Objetos indirectos y árbol de páginas (`/Catalog` → `/Pages` → `/Kids`).
- Flujos sin comprimir y **FlateDecode** (zlib/DEFLATE).
- Objetos comprimidos en flujos `/ObjStm`.
- Extracción de operadores de texto `Tj`, `TJ`, `'` y `"`, y metadatos
  `/Title` y `/Author` (incluido UTF-16BE).

Limitaciones deliberadas:

- No descifra documentos protegidos y no soporta DRM.
- No aplica filtros distintos de FlateDecode (LZW, JPX, ASCII85, etc.).
- No interpreta mapas de glifos solo presentes en `/ToUnicode` de fuentes
  embebidas: el texto puede ser aproximado en algunos PDF.
- No hace OCR: un PDF escaneado (solo imágenes) no produce texto. En ese caso
  cada página aparece con el aviso "(Esta pagina no contiene texto
  seleccionable.)".
- Los predicadores (`/DecodeParms`) de flujos de contenido no se aplican;
  es poco frecuente en flujos de texto.

### EPUB

- Se recorren `container.xml`, el OPF y el *spine*; los capítulos XHTML se
  convierten a texto. No se renderiza CSS ni el diseño original.
- EPUB sin índice legible o con XML malformado puede producir texto parcial.
- Se admite ZIP con métodos *store* (0) y *deflate* (8).

### DOCX / ODT

- Se extrae el texto de `word/document.xml` y `content.xml`; no se conserva
  el formato enriquecido (negritas, tablas como texto lineal).
- No se procesan macros, imágenes ni objetos incrustados.

### RTF

- Se interpretan los grupos, las palabras de control más comunes
  (`\par`, `\line`, `\tab`, `\uN`, `\'hh`) y se descartan las tablas de
  fuentes, colores, estilos e imágenes.
- Determinadas tablas o controladores exóticos pueden omitirse.

### HTML

- Se descarta `script`, `style` y `head`. El contenido generado por
  JavaScript no se ejecuta (no hay motor de scripting).

### Archivos desconocidos / binarios

- Se almacenan con metadatos y diagnóstico, pero no son legibles.

## Límites de seguridad

- Tamaño máximo de flujo descomprimido: 64 MiB por flujo (`PDF_STREAM_MAX`).
- Límite de carga en memoria de la fuente: 64 MiB; por encima se lee por
  ventanas (`MILECTOR_SOURCE_MEMORY_LIMIT`).
- La importación copia a temporal y mueve de forma atómica; ante error,
  limpia los temporales.
