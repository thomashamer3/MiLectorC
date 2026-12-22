# Empaquetado para Windows

param(
    [string]$Config = "Release",
    [string]$BuildDir = "build/release"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
Push-Location $root
try {
    cmake -S . -B $BuildDir -DCMAKE_BUILD_TYPE=$Config
    cmake --build $BuildDir --config $Config
    cmake --build $BuildDir --target package --config $Config
    Write-Host "Paquete generado en $BuildDir"
} finally {
    Pop-Location
}
