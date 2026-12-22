param(
    [string]$Cli = 'arduino-cli.exe',
    [string]$Libraries = '',
    [string]$BuildPath = (Join-Path $env:TEMP 'sunset-rush-arduino-build')
)
$ErrorActionPreference = 'Stop'
$project = Split-Path -Parent $PSScriptRoot
$build = Join-Path $project 'build'
$out = Join-Path $build 'firmware'
if ($Cli -eq 'arduino-cli.exe' -and !(Get-Command $Cli -ErrorAction SilentlyContinue)) {
    $Cli = Join-Path $env:LOCALAPPDATA 'Programs\Arduino IDE\resources\app\lib\backend\resources\arduino-cli.exe'
}
$board = 'esp32:esp32:m5stack_cardputer:FlashSize=8M,PartitionScheme=default_8MB,CDCOnBoot=cdc'
$options = @('compile','--fqbn',$board)
if ($Libraries) { $options += @('--libraries',$Libraries) }
$options += @('--build-path',$BuildPath,'--output-dir',$out,'--build-property','compiler.optimization_flags=-O2',$project)
& $Cli @options
if ($LASTEXITCODE -ne 0) { throw 'ESP32-S3 compilation failed.' }
$map = Join-Path $out 'sunset_rush.ino.map'
foreach ($symbol in 'rush_draw_rows','rush_transform_rows','rush_trace_rays','rush_shade_row','rush_orbit_row') {
    if (!(Select-String -LiteralPath $map -Quiet -Pattern ("0x[0-9a-f]+\s+" + $symbol + "\s*$"))) {
        throw "Expected linked function missing from the ELF map: $symbol"
    }
}
$app = Join-Path $build 'SunsetRush-v1.4.1-SD.bin'
Copy-Item -LiteralPath (Join-Path $out 'sunset_rush.ino.bin') -Destination $app
Get-FileHash -Algorithm SHA256 -LiteralPath $app
