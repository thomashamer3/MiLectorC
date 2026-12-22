# Fixtures de prueba

Archivos de ejemplo usados por `tests/unit/test_core.c` y
`tests/integration/test_integration.c`. Se versionan para que las pruebas no
dependan de herramientas externas.

| Archivo | Descripción |
|---|---|
| `sample.epub` | EPUB con portada, metadatos y dos capítulos |
| `sample.pdf` | PDF de dos páginas con flujo sin comprimir |
| `sample_flate.pdf` | Igual, con flujo `FlateDecode` |
| `sample.html` | HTML con título, entidades y un `script` que debe descartarse |
| `sample.rtf` | RTF con `\par`, `\uN` y `\'hh` |
| `sample.docx` | DOCX con dos párrafos y metadatos |
| `sample.odt` | ODT con título, párrafos y metadatos |

## Regeneración

```sh
pwsh -File scripts/generate_fixtures.ps1
```

El script usa .NET (`System.IO.Compression`) para construir los ZIP de DOCX y
ODT y para generar el flujo zlib del PDF con `FlateDecode`. `sample.epub` no
se regenera por el script: es un contenedor estable creado aparte.
