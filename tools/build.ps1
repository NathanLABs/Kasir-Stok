# Siapkan compiler, build, dan jalankan tes dengan satu perintah.
#   powershell -File tools/build.ps1                          build saja
#   powershell -File tools/build.ps1 -Test                    build dan semua tes
#   powershell -File tools/build.ps1 -Test -Filter tst_money  build dan tes tertentu (regex)
param(
    [ValidateSet('release', 'debug')][string]$Preset = 'release',
    [switch]$Test,
    [string]$Filter = '',
    [switch]$Clean
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot

$installer = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer'
$vswhere = Join-Path $installer 'vswhere.exe'
if (-not (Test-Path $vswhere)) { Write-Host 'Visual Studio belum terpasang.'; exit 1 }
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (-not $vs) { Write-Host 'Komponen "Desktop development with C++" belum terpasang.'; exit 1 }

if (-not $env:VSCMD_VER) {
    $env:VSCMD_SKIP_SENDTELEMETRY = '1'
    $env:PATH = "$installer;$env:PATH"
    cmd /c "`"$vs\VC\Auxiliary\Build\vcvars64.bat`" >nul && set" | ForEach-Object {
        if ($_ -match '^([^=]+)=(.*)$') { Set-Item -Path "env:$($matches[1])" -Value $matches[2] }
    }
}
$env:VSLANG = '1033' # pesan compiler selalu bahasa Inggris, supaya Ninja bisa membacanya
$tools = "$vs\Common7\IDE\CommonExtensions\Microsoft\CMake"
$env:PATH = "$tools\CMake\bin;$tools\Ninja;$env:PATH"

Push-Location $root
try {
    if ($Clean -and (Test-Path "build/$Preset")) { Remove-Item -Recurse -Force "build/$Preset" }
    cmake --preset $Preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    cmake --build --preset $Preset
    if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
    if ($Test) {
        $ctestArgs = @('--preset', $Preset)
        if ($Filter) { $ctestArgs += @('-R', "^($Filter)(\.|`$)") }
        $summary = ''
        ctest @ctestArgs | ForEach-Object { $_; if ($_ -match '% tests passed') { $summary = $_ } }
        $code = $LASTEXITCODE
        if ($summary) { $summary }
        exit $code
    }
} finally {
    Pop-Location
}
