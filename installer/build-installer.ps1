#   powershell -ExecutionPolicy Bypass -File installer/build-installer.ps1 [-SkipTests]
param([switch]$SkipTests)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$app = Join-Path $root 'dist\app'

$iscc = "$env:LOCALAPPDATA\Programs\Inno Setup 6\ISCC.exe", "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" |
    Where-Object { Test-Path $_ } | Select-Object -First 1
if (-not $iscc) { Write-Host 'Inno Setup 6 belum terpasang. Unduh dari https://jrsoftware.org/isdl.php'; exit 1 }
$qt = if ($env:KASIRSTOK_QT) { $env:KASIRSTOK_QT } else { 'C:/Qt/6.12.1/msvc2022_64' }

& (Join-Path $root 'tools\build.ps1') -Clean -Test:(-not $SkipTests)
if ($LASTEXITCODE -ne 0) { Write-Host 'Build atau tesnya gagal, jadi installer tidak dibuat.'; exit 1 }

if (Test-Path $app) { Remove-Item -Recurse -Force $app }
New-Item -ItemType Directory -Force $app | Out-Null
Copy-Item (Join-Path $root 'build\release\bin\KasirStok.exe') $app

# hanya plugin yang dipakai
& "$qt/bin/windeployqt.exe" --release --no-translations --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw `
    --no-compiler-runtime --skip-plugin-types styles,generic,networkinformation,printsupport `
    --exclude-plugins qsqlibase,qsqlmimer,qsqloci,qsqlodbc,qsqlpsql,qgif,qopensslbackend,qcertonlybackend --dir $app (Join-Path $app 'KasirStok.exe') | Out-Null
if ($LASTEXITCODE -ne 0) { Write-Host 'windeployqt gagal.'; exit 1 }

$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$vs = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$crt = Get-ChildItem "$vs\VC\Redist\MSVC\*\x64\Microsoft.VC*.CRT" -Directory | Sort-Object FullName | Select-Object -Last 1
if (-not $crt) { Write-Host 'Folder Redist Visual C++ tidak ditemukan.'; exit 1 }
foreach ($name in 'msvcp140.dll', 'msvcp140_1.dll', 'msvcp140_2.dll', 'vcruntime140.dll', 'vcruntime140_1.dll') {
    Copy-Item (Join-Path $crt.FullName $name) $app
}

$licenses = Join-Path $app 'licenses'
New-Item -ItemType Directory -Force $licenses | Out-Null
Copy-Item (Join-Path $root 'resources\licenses\*.txt') $licenses
Copy-Item (Join-Path $root 'resources\fonts\OFL.txt') $licenses

$version = [regex]::Match((Get-Content (Join-Path $root 'CMakeLists.txt') -Raw), 'project\(KasirStok VERSION ([0-9.]+)').Groups[1].Value
& $iscc /Qp "/DVersion=$version" "/DAppDir=$app" (Join-Path $PSScriptRoot 'KasirStok.iss')
if ($LASTEXITCODE -ne 0) { Write-Host 'Inno Setup gagal.'; exit 1 }
$setup = Get-Item (Join-Path $root "dist\KasirStok-$version-setup.exe")
if (-not (Test-Path (Join-Path $root 'google-client.json'))) { Write-Host 'google-client.json tidak ada, jadi installer ini tanpa Google Sheets. Lihat docs/daftar-google.md.' }
Write-Host ('{0}: {1:N1} MB, isinya {2:N1} MB' -f $setup.Name, ($setup.Length / 1MB), ((Get-ChildItem $app -Recurse | Measure-Object Length -Sum).Sum / 1MB))
exit 0
