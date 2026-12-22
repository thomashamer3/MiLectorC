# Configura, compila y ejecuta las pruebas de MiLectorC en Windows.
param(
    [ValidateSet("Debug", "Release")]
    [string]$Type = "Debug"
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
Push-Location $root
try {
    $buildDir = "build/$($Type.ToLower())"
    cmake -S . -B $buildDir -DCMAKE_BUILD_TYPE=$Type
    cmake --build $buildDir
    ctest --test-dir $buildDir --output-on-failure
} finally {
    Pop-Location
}
