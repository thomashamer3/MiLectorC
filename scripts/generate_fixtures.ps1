# Genera los fixtures binarios y de marcado usados por las pruebas de
# MiLectorC. Los archivos resultantes se guardan en tests/fixtures y se
# versionan para que la integracion continua no necesite generarlos.
#
# Uso:  pwsh -File scripts/generate_fixtures.ps1 [-OutputDir <ruta>]

param(
    [string]$OutputDir = (Join-Path $PSScriptRoot "..\tests\fixtures")
)

$ErrorActionPreference = "Stop"
$OutputDir = [System.IO.Path]::GetFullPath($OutputDir)
[System.IO.Directory]::CreateDirectory($OutputDir) | Out-Null

function Get-Utf8([string]$text) {
    return ,([System.Text.Encoding]::UTF8.GetBytes($text))
}

function New-Zlib([byte[]]$data) {
    $ms = New-Object System.IO.MemoryStream
    $ms.WriteByte(0x78)
    $ms.WriteByte(0x9C)
    $ds = New-Object System.IO.Compression.DeflateStream(
        $ms, [System.IO.Compression.CompressionMode]::Compress, $true)
    $ds.Write($data, 0, $data.Length)
    $ds.Dispose()
    $deflated = $ms.ToArray()
    $ms.Dispose()

    $a = 1
    $b = 0
    foreach ($byte in $data) {
        $a = ($a + $byte) % 65521
        $b = ($b + $a) % 65521
    }
    $adler = [uint32](([long]$b -shl 16) -bor [long]$a)

    $out = New-Object System.IO.MemoryStream
    $out.Write($deflated, 0, $deflated.Length)
    $adlerBytes = [System.BitConverter]::GetBytes($adler)
    if ([System.BitConverter]::IsLittleEndian) {
        [array]::Reverse($adlerBytes)
    }
    $out.Write($adlerBytes, 0, 4)
    $result = $out.ToArray()
    $out.Dispose()
    return ,$result
}

function Get-MinimalPdf([string]$title, [string]$author, [bool]$flate) {
    $page1 = "BT /F1 18 Tf 72 720 Td (Hola mundo desde MiLectorC.) Tj " +
             "0 -24 Td (Segunda linea con tildes: accion, nino, corazon.) Tj ET" + "`n"
    $page2 = "BT /F1 18 Tf 72 720 Td (Pagina dos del documento PDF.) Tj ET" + "`n"

    $parts = New-Object System.Collections.Generic.List[object]
    $parts.Add((Get-Utf8 "%PDF-1.5`n"))

    function Add-Text([string]$text) {
        $parts.Add((Get-Utf8 $text))
    }

    function Add-Stream([byte[]]$content) {
        if ($flate) {
            $encoded = New-Zlib $content
            Add-Text "stream`n"
            $parts.Add($encoded)
            Add-Text "`nendstream`nendobj`n"
        } else {
            Add-Text "stream`n"
            $parts.Add($content)
            Add-Text "endstream`nendobj`n"
        }
    }

    Add-Text "1 0 obj`n<< /Type /Catalog /Pages 2 0 R >>`nendobj`n"
    Add-Text "2 0 obj`n<< /Type /Pages /Kids [3 0 R 6 0 R] /Count 2 >>`nendobj`n"

    $c1 = Get-Utf8 $page1
    $len1 = if ($flate) { (New-Zlib $c1).Length } else { $c1.Length }
    Add-Text ("3 0 obj`n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] " +
              "/Contents 4 0 R /Resources << /Font << /F1 5 0 R >> >> >>`nendobj`n")
    $filter = if ($flate) { " /Filter /FlateDecode" } else { "" }
    Add-Text "4 0 obj`n<< /Length $len1$filter >>`n"
    Add-Stream $c1

    Add-Text "5 0 obj`n<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica >>`nendobj`n"

    $c2 = Get-Utf8 $page2
    $len2 = if ($flate) { (New-Zlib $c2).Length } else { $c2.Length }
    Add-Text ("6 0 obj`n<< /Type /Page /Parent 2 0 R /MediaBox [0 0 612 792] " +
              "/Contents 7 0 R /Resources << /Font << /F1 5 0 R >> >> >>`nendobj`n")
    Add-Text "7 0 obj`n<< /Length $len2$filter >>`n"
    Add-Stream $c2

    Add-Text "8 0 obj`n<< /Title ($title) /Author ($author) >>`nendobj`n"
    Add-Text "trailer`n<< /Root 1 0 R /Info 8 0 R >>`n%%EOF`n"

    $total = 0
    foreach ($p in $parts) { $total += $p.Length }
    $buffer = New-Object byte[] $total
    $offset = 0
    foreach ($p in $parts) {
        [array]::Copy($p, 0, $buffer, $offset, $p.Length)
        $offset += $p.Length
    }
    return ,$buffer
}

function New-Zip([string]$path, [hashtable]$entries) {
    $stream = [System.IO.File]::Open($path, [System.IO.FileMode]::Create)
    try {
        $zip = New-Object System.IO.Compression.ZipArchive(
            $stream, [System.IO.Compression.ZipArchiveMode]::Create, $true)
        try {
            foreach ($name in $entries.Keys) {
                $entry = $zip.CreateEntry($name,
                    [System.IO.Compression.CompressionLevel]::Optimal)
                $entryStream = $entry.Open()
                try {
                    $bytes = Get-Utf8 $entries[$name]
                    $entryStream.Write($bytes, 0, $bytes.Length)
                } finally {
                    $entryStream.Dispose()
                }
            }
        } finally {
            $zip.Dispose()
        }
    } finally {
        $stream.Dispose()
    }
}

# --- PDF sin comprimir y con FlateDecode -----------------------------------
[System.IO.File]::WriteAllBytes((Join-Path $OutputDir "sample.pdf"),
    (Get-MinimalPdf "Documento de Prueba PDF" "Autor PDF" $false))
[System.IO.File]::WriteAllBytes((Join-Path $OutputDir "sample_flate.pdf"),
    (Get-MinimalPdf "Documento PDF Flate" "Autor Flate" $true))

# --- HTML -------------------------------------------------------------------
$html = @'
<!DOCTYPE html>
<html>
<head><title>Documento HTML de prueba</title></head>
<body>
<h1>Titulo HTML</h1>
<p>Hola mundo HTML con <strong>negrita</strong> y &aacute; &ntilde;.</p>
<p>Segundo parrafo.</p>
<script>var oculto = "no debe aparecer";</script>
</body>
</html>
'@
[System.IO.File]::WriteAllBytes((Join-Path $OutputDir "sample.html"), (Get-Utf8 $html))

# --- RTF --------------------------------------------------------------------
$rtf = "{\rtf1\ansi\deff0" + "`n" +
       "{\fonttbl{\f0 Times New Roman;}}" + "`n" +
       "\f0\fs24 Hola mundo RTF.\par " +
       "Segunda linea con \u225? y \'e9 acento.\par" + "`n" +
       "}"
[System.IO.File]::WriteAllBytes((Join-Path $OutputDir "sample.rtf"), (Get-Utf8 $rtf))

# --- DOCX -------------------------------------------------------------------
$docx = @{
    "word/document.xml" = @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main">
<w:body>
<w:p><w:r><w:t>Hola mundo DOCX.</w:t></w:r></w:p>
<w:p><w:r><w:t>Segundo parrafo con </w:t></w:r><w:r><w:t>varias ejecuciones.</w:t></w:r></w:p>
</w:body>
</w:document>
'@
    "docProps/core.xml" = @'
<?xml version="1.0" encoding="UTF-8"?>
<cp:coreProperties xmlns:cp="http://schemas.openxmlformats.org/package/2006/metadata/core-properties" xmlns:dc="http://purl.org/dc/elements/1.1/">
<dc:title>Documento DOCX de prueba</dc:title>
<dc:creator>Autor DOCX</dc:creator>
</cp:coreProperties>
'@
    "[Content_Types].xml" = @'
<?xml version="1.0" encoding="UTF-8" standalone="yes"?>
<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
<Default Extension="xml" ContentType="application/xml"/>
</Types>
'@
}
New-Zip (Join-Path $OutputDir "sample.docx") $docx

# --- ODT --------------------------------------------------------------------
$odt = @{
    "content.xml" = @'
<?xml version="1.0" encoding="UTF-8"?>
<office:document-content xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" xmlns:text="urn:oasis:names:tc:opendocument:xmlns:text:1.0">
<office:body><office:text>
<text:h text:outline-level="1">Titulo ODT</text:h>
<text:p>Primer parrafo ODT con <text:span>estilo</text:span>.</text:p>
<text:p>Segundo parrafo.</text:p>
</office:text></office:body>
</office:document-content>
'@
    "meta.xml" = @'
<?xml version="1.0" encoding="UTF-8"?>
<office:document-meta xmlns:office="urn:oasis:names:tc:opendocument:xmlns:office:1.0" xmlns:dc="http://purl.org/dc/elements/1.1/" xmlns:meta="urn:oasis:names:tc:opendocument:xmlns:meta:1.0">
<office:meta><dc:title>Documento ODT de prueba</dc:title><meta:initial-creator>Autor ODT</meta:initial-creator></office:meta>
</office:document-meta>
'@
    "META-INF/manifest.xml" = @'
<?xml version="1.0" encoding="UTF-8"?>
<manifest:manifest xmlns:manifest="urn:oasis:names:tc:opendocument:xmlns:manifest:1.0">
<manifest:file-entry manifest:full-path="content.xml" manifest:media-type="text/xml"/>
</manifest:manifest>
'@
}
New-Zip (Join-Path $OutputDir "sample.odt") $odt

Write-Host "Fixtures generados en $OutputDir"
