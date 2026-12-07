param([switch]$Check)
$ErrorActionPreference = 'Stop'
$projectRoot = Split-Path -Parent $PSScriptRoot
$formatter = (Get-Command clang-format -ErrorAction SilentlyContinue).Source
if (-not $formatter -and $env:OS -eq 'Windows_NT' -and ${env:ProgramFiles(x86)}) {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere -PathType Leaf) {
        $installations = @(& $vswhere -latest -products '*' -property installationPath)
        if ($LASTEXITCODE -eq 0 -and $installations.Count -gt 0 -and $installations[0]) {
            $formatter = Join-Path $installations[0] 'VC\Tools\Llvm\x64\bin\clang-format.exe'
        }
    }
}
if (-not $formatter -or -not (Test-Path -LiteralPath $formatter)) {
    throw 'clang-format was not found. Use Visual Studio LLVM tools or clang-format 22.1.3.'
}
$expectedVersion = '22.1.3'
$actualVersion = & $formatter --version
if ($actualVersion -notmatch "version $([regex]::Escape($expectedVersion))(?:\s|$)") {
    throw "clang-format $expectedVersion required; found: $actualVersion. Install with python -m pip install clang-format==$expectedVersion."
}
$files = @(Get-ChildItem -LiteralPath "$projectRoot\src", "$projectRoot\tests" -Recurse -File |
    Where-Object Extension -In '.cpp', '.h')
$files += Get-Item -LiteralPath "$projectRoot\android\app\src\main\java\org\vulkantest\app\MainActivity.java"
foreach ($file in $files) {
    if ($Check) {
        & $formatter --dry-run --Werror $file.FullName
    } else {
        & $formatter -i $file.FullName
    }
    if ($LASTEXITCODE -ne 0) { throw "Formatting failed: $($file.FullName)" }
}
Write-Output "Formatting $(if ($Check) {'checked'} else {'applied'}): $($files.Count) files"
