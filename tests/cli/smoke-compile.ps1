param(
    [string]$Compiler,
    [string]$BuildDir = "build",
    [string]$Fixture = "tests/compiler/fixtures/valid/04_function.ind",
    [string]$Output = "build/smoke/function.indi"
)

$ErrorActionPreference = "Stop"

if ([string]::IsNullOrWhiteSpace($Compiler)) {
    $Compiler = Join-Path $BuildDir "bin/idcompiler"
    if (-not (Test-Path -LiteralPath $Compiler)) {
        $Compiler = Join-Path $BuildDir "bin/idcompiler.exe"
    }
}
if (-not (Test-Path -LiteralPath $Compiler)) {
    throw "Compiler executable not found: $Compiler"
}
if (-not (Test-Path -LiteralPath $Fixture)) {
    throw "Fixture not found: $Fixture"
}

$outputDirectory = Split-Path -Parent $Output
if (-not [string]::IsNullOrWhiteSpace($outputDirectory)) {
    New-Item -ItemType Directory -Force -Path $outputDirectory | Out-Null
}

& $Compiler compile $Fixture -o $Output
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

& $Compiler verify $Output
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}

$dump = & $Compiler dump $Output
if ($LASTEXITCODE -ne 0) {
    exit $LASTEXITCODE
}
if ([string]::IsNullOrWhiteSpace(($dump -join "`n"))) {
    throw "Compiler dump was empty: $Output"
}
$dump | Set-Content -LiteralPath "$Output.txt" -Encoding utf8

Write-Host "Compiler smoke test passed: $Output"
