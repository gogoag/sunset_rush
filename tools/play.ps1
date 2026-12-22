param([switch]$BuildOnly)

$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = Join-Path $project 'build'
$exe = Join-Path $build 'SunsetRush-v1.4.1-PC.exe'
$player = Join-Path $PSScriptRoot 'play_win.cpp'
[string[]]$sources = Get-ChildItem -LiteralPath (Join-Path $project 'src') -File -Filter '*.cpp' |
    Select-Object -ExpandProperty FullName

$compiler = (Get-Command 'g++.exe' -CommandType Application -ErrorAction SilentlyContinue |
    Select-Object -First 1).Source
if (-not $compiler) {
    $compiler = 'C:\MinGW-w64\mingw64\bin\g++.exe'
    if (-not (Test-Path -LiteralPath $compiler)) {
        throw 'Add MinGW-w64 g++.exe with C++17 support to PATH and try again.'
    }
}

New-Item -ItemType Directory -Path $build -Force | Out-Null
& $compiler -std=c++17 -O2 -static -s -mwindows -DRUSH_DESKTOP $player @sources -lgdi32 -luser32 -lwinmm -o $exe
if ($LASTEXITCODE -ne 0) { throw "PC build failed (g++ exit code $LASTEXITCODE)." }
Write-Output "Built $exe"
if (-not $BuildOnly) {
    Start-Process -FilePath $exe -WorkingDirectory $build
}
