# Pasang installernya sungguhan ke folder uji, coba aplikasinya, pasang ulang, lalu hapus.
# Data toko dan folder Dokumen tidak disentuh.
#   powershell -ExecutionPolicy Bypass -File installer/check-install.ps1
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent $PSScriptRoot
$setup = Get-ChildItem (Join-Path $root 'dist\KasirStok-*-setup.exe') -ErrorAction SilentlyContinue | Sort-Object LastWriteTime | Select-Object -Last 1
if (-not $setup) { Write-Host 'GAGAL: installer belum dibuat. Jalankan installer/build-installer.ps1.'; exit 1 }
$key = 'HKCU:\Software\Microsoft\Windows\CurrentVersion\Uninstall\{6F0B9E52-3C1D-4E0B-9C7A-2D5B8A4E71C3}_is1'
if (Test-Path $key) { Write-Host 'BERHENTI: Kasir Stok sudah terpasang di komputer ini, dan uji ini akan mengubah pemasangannya.'; exit 1 }

$work = Join-Path ([IO.Path]::GetTempPath()) ('kasirstok-uji-' + [Guid]::NewGuid().ToString('N').Substring(0, 8))
$app = Join-Path $work 'app'; $data = Join-Path $work 'data'; $prep = Join-Path $work 'prep'
$failures = 0
function Check([bool]$ok, [string]$what) {
    Write-Host $(if ($ok) { "  ok     $what" } else { "  GAGAL  $what" })
    if (-not $ok) { $script:failures++ }
}
function Run([string]$file, [string[]]$arguments) {
    $p = Start-Process -FilePath $file -ArgumentList $arguments -PassThru -Wait
    return $p.ExitCode
}
Add-Type -Namespace KasirStok -Name Windows -MemberDefinition @'
private delegate bool Each(IntPtr window, IntPtr data);
[DllImport("user32.dll")] private static extern bool EnumWindows(Each each, IntPtr data);
[DllImport("user32.dll")] private static extern uint GetWindowThreadProcessId(IntPtr window, out int process);
[DllImport("user32.dll")] private static extern bool IsWindowVisible(IntPtr window);
[DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
public static void Close(int process) {
    EnumWindows((window, data) => {
        int owner; GetWindowThreadProcessId(window, out owner);
        if (owner == process && IsWindowVisible(window)) PostMessage(window, 0x10, IntPtr.Zero, IntPtr.Zero);
        return true;
    }, IntPtr.Zero);
}
'@
# Seperti menekan tombol X di jendelanya.
function Close-App($process) {
    [KasirStok.Windows]::Close($process.Id)
    if ($process.WaitForExit(10000)) { return }
    $process.Kill(); $process.WaitForExit()
    Check $false 'aplikasinya bisa ditutup'
}
$quiet = '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/TASKS=""', "/DIR=`"$app`"", "/PREPDIR=`"$prep`""

try {
    # Folder yang sudah berisi file program lain: tidak boleh ada yang terhapus.
    $strangers = (Join-Path $app 'program-lain.dll'), (Join-Path $app 'plugins\program-lain.txt')
    foreach ($file in $strangers) { New-Item -ItemType File -Force -Value 'milik program lain' $file | Out-Null }
    Write-Host "Memasang $($setup.Name)"
    Check ((Run $setup.FullName $quiet) -eq 0) 'terpasang tanpa hak administrator'
    $exe = Join-Path $app 'KasirStok.exe'
    Check (Test-Path $exe) 'programnya ada'
    Check ((Get-ChildItem $prep -Recurse -File).Name -join ',' -eq 'BACA-DULU.txt') 'folder Preparation hanya berisi petunjuk'
    foreach ($license in 'MIT.txt', 'LGPL-3.0.txt', 'GPL-3.0.txt', 'OFL.txt') { Check (Test-Path (Join-Path $app "licenses\$license")) "lisensi $license ikut" }

    # Seperti komputer yang belum pernah dipasangi Qt atau Visual Studio.
    $path = $env:PATH
    $env:PATH = "$env:SystemRoot\System32;$env:SystemRoot"
    Get-ChildItem env: | Where-Object { $_.Name -like 'QT*' -or $_.Name -eq 'KASIRSTOK_QT' } | ForEach-Object { Remove-Item "env:$($_.Name)" }
    $env:KASIRSTOK_DATA_DIR = $data
    Check ((Run $exe @('--smoke')) -eq 0) 'toko contoh, penjualan, PDF, dan cadangan berhasil'
    $report = Get-Content (Join-Path $data 'smoke.txt') -Encoding UTF8
    $foreign = $report | Where-Object { $_ -like 'modul *' } | ForEach-Object { $_.Substring(6) } |
        Where-Object { -not $_.StartsWith($app, 'OrdinalIgnoreCase') -and -not $_.StartsWith($env:SystemRoot, 'OrdinalIgnoreCase') -and
                       -not $_.StartsWith("$env:ProgramFiles\WindowsApps", 'OrdinalIgnoreCase') }
    Check (-not $foreign) "semua DLL dari folder aplikasi atau Windows $foreign"
    foreach ($file in 'KasirStok.db', 'struk.pdf', 'layar.png') { Check ((Get-Item (Join-Path $data $file)).Length -gt 5000) "$file dibuat" }

    $slowest = 0
    foreach ($round in 1..3) {
        $log = Join-Path $data 'log\kasirstok.log'
        if (Test-Path $log) { Remove-Item $log }
        $p = Start-Process -FilePath $exe -PassThru
        $limit = (Get-Date).AddSeconds(15)
        do { Start-Sleep -Milliseconds 100; $ready = if (Test-Path $log) { Select-String -Path $log -Pattern 'Siap dalam (\d+) ms' } }
        while (-not $ready -and (Get-Date) -lt $limit)
        $ms = if ($ready) { [int]$ready.Matches[0].Groups[1].Value } else { 99999 }
        $slowest = [Math]::Max($slowest, $ms)
        Close-App $p
    }
    Check ($slowest -lt 3000) "terbuka sampai layar masuk dalam $slowest ms (batasnya 3000)"

    $before = (Get-FileHash (Join-Path $data 'KasirStok.db')).Hash
    Set-Content (Join-Path $prep 'BACA-DULU.txt') 'catatan saya sendiri'
    Check ((Run $setup.FullName $quiet) -eq 0) 'pasang ulang di atasnya'
    Check ((Get-FileHash (Join-Path $data 'KasirStok.db')).Hash -eq $before) 'datanya tidak berubah'
    Check ((Get-Content (Join-Path $prep 'BACA-DULU.txt')) -eq 'catatan saya sendiri') 'isi folder Preparation tidak ditimpa'

    # Selama aplikasinya terbuka, pemasangan tidak boleh mengganti filenya.
    $p = Start-Process -FilePath $exe -PassThru
    Start-Sleep -Seconds 2
    Check ((Run $setup.FullName $quiet) -ne 0) 'pemasangan menolak selama aplikasinya berjalan'
    Close-App $p

    Check ((Run (Join-Path $app 'unins000.exe') @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART')) -eq 0) 'aplikasinya bisa dihapus'
    foreach ($i in 1..50) { if (-not (Test-Path $exe)) { break }; Start-Sleep -Milliseconds 100 }
    Check (-not (Test-Path $exe)) 'programnya hilang'
    Check (Test-Path (Join-Path $data 'KasirStok.db')) 'data tokonya masih ada'
    Check (Test-Path (Join-Path $prep 'BACA-DULU.txt')) 'folder Preparation masih ada'
    foreach ($file in $strangers) { Check (Test-Path $file) "$(Split-Path -Leaf $file) milik program lain tidak tersentuh" }
    Check (-not (Test-Path $key)) 'catatan pemasangannya bersih'
}
finally {
    # Kalau berhenti di tengah jalan, pemasangan ujinya tetap dibersihkan.
    if ((Test-Path $key) -and (Test-Path (Join-Path $app 'unins000.exe'))) { [void](Run (Join-Path $app 'unins000.exe') @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART')) }
    if ($path) { $env:PATH = $path }
    Remove-Item env:KASIRSTOK_DATA_DIR -ErrorAction SilentlyContinue
    if (Test-Path $work) { Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue }
}
if ($failures) { Write-Host "$failures pemeriksaan gagal."; exit 1 }
Write-Host 'Semua pemeriksaan lulus.'
exit 0
