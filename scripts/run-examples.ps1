param(
    [string]$BuildDir = "build"
)

$ErrorActionPreference = "Stop"
$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not [System.IO.Path]::IsPathRooted($BuildDir)) {
    $BuildDir = Join-Path $repoRoot $BuildDir
}

function Find-ExampleTool([string]$Component, [string]$Name) {
    foreach ($relative in @("$Component/$Name", "$Component/$Name.exe", "$Component/Debug/$Name.exe", "$Component/Release/$Name.exe")) {
        $candidate = Join-Path $BuildDir $relative
        if (Test-Path -LiteralPath $candidate -PathType Leaf) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw "Cannot find $Name under $BuildDir. Build the repository first."
}

$compiler = Find-ExampleTool "bin" "idcompiler"
$runner = Find-ExampleTool "bin" "indigo"
$outputDir = Join-Path $BuildDir "examples"
New-Item -ItemType Directory -Force -Path $outputDir | Out-Null

function Compile-Example([string]$Source, [string]$Name) {
    $inputFile = Join-Path $repoRoot "examples/$Source"
    $binaryFile = Join-Path $outputDir "$Name.indi"
    & $compiler compile $inputFile -o $binaryFile --debug | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Compilation failed: $Source" }
    & $compiler verify $binaryFile | Out-Host
    if ($LASTEXITCODE -ne 0) { throw "Verification failed: $Source" }
    return $binaryFile
}

function Invoke-Example([string]$Binary, [string[]]$Options) {
    $result = @(& $runner $Binary @Options)
    if ($LASTEXITCODE -ne 0) { throw "Execution failed: $Binary" }
    return ($result -join "`n").Trim()
}

function Assert-Example([string]$Name, [string]$Expected, [string]$Actual) {
    if ($Actual -ne $Expected) {
        throw "$Name expected '$Expected', got '$Actual'"
    }
    Write-Host "$Name -> $Actual"
}

$basics = Compile-Example "basics.ind" "basics"
Assert-Example "basics" "12" (Invoke-Example $basics @())

$modules = Compile-Example "modules/main.ind" "modules"
Assert-Example "modules" "55" (Invoke-Example $modules @())

$standardLibrary = Compile-Example "stdlib.ind" "stdlib"
$standardOutput = Invoke-Example $standardLibrary @("--stdlib")
Assert-Example "standard library" "Hello, Indigo 中😀`nsqrt(81) = 9`n10" $standardOutput

$sqlite = Compile-Example "sqlite_runtime_demo.ind" "sqlite_runtime_demo"
Assert-Example "sqlite memory" "2" (Invoke-Example $sqlite @("--db", "Main=:memory:", "--schema"))

$workflow = Compile-Example "sqlite_workflow.ind" "sqlite_workflow"
# Each run owns a new database. Never reset or delete a user's persistent database.
$database = Join-Path $outputDir ("workflow-" + [guid]::NewGuid().ToString("N") + ".sqlite")
try {
    $binding = @("--db", "Main=$database")
    Assert-Example "sqlite workflow" "1" (Invoke-Example $workflow ($binding + @("--schema")))
    Assert-Example "sqlite reopened count" "1" (Invoke-Example $workflow ($binding + @("--entry", "CountUsers")))
    $adults = Invoke-Example $workflow ($binding + @("--entry", "Adults", "--arg", "18"))
    if (-not $adults.Contains('Alice') -or $adults.Contains('Bob') -or $adults.Contains('Discarded')) {
        throw "Unexpected persisted adults: $adults"
    }
    Write-Host "sqlite reopened adults -> $adults"
} finally {
    foreach ($suffix in @("", "-journal", "-wal", "-shm")) {
        $ownedFile = $database + $suffix
        if (Test-Path -LiteralPath $ownedFile -PathType Leaf) {
            Remove-Item -LiteralPath $ownedFile
        }
    }
}

Write-Host "All examples passed. Compiled modules: $outputDir"
