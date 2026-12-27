# pasang, coba, pasang ulang, hapus. data toko asli tidak disentuh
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
[DllImport("user32.dll")] private static extern int GetWindowTextLengthW(IntPtr window);
[DllImport("user32.dll")] private static extern bool PostMessage(IntPtr window, uint message, IntPtr w, IntPtr l);
public static int Close(int process) {
    int closed = 0;
    EnumWindows((window, data) => {
        int owner; GetWindowThreadProcessId(window, out owner);
        if (owner == process && IsWindowVisible(window) && GetWindowTextLengthW(window) > 0) { PostMessage(window, 0x10, IntPtr.Zero, IntPtr.Zero); ++closed; }
        return true;
    }, IntPtr.Zero);
    return closed;
}
'@
function Close-App($process) {
    # jendelanya bisa belum muncul
    foreach ($i in 1..50) { if ([KasirStok.Windows]::Close($process.Id)) { break }; Start-Sleep -Milliseconds 100 }
    if ($process.WaitForExit(10000)) { return }
    $process.Kill(); $process.WaitForExit()
    Check $false 'aplikasinya bisa ditutup'
}
function Wait-Log([string]$log, [string]$text) {
    foreach ($i in 1..150) {
        if ((Test-Path $log) -and (Select-String -Path $log -Pattern $text)) { return $true }
        Start-Sleep -Milliseconds 100
    }
    return $false
}
$quiet = '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', '/CURRENTUSER', '/TASKS=""', "/DIR=`"$app`"", "/PREPDIR=`"$prep`""

try {
    # file program lain di folder itu tidak boleh ikut terhapus
    $strangers = (Join-Path $app 'program-lain.dll'), (Join-Path $app 'plugins\program-lain.txt')
    foreach ($file in $strangers) { New-Item -ItemType File -Force -Value 'milik program lain' $file | Out-Null }
    Write-Host "Memasang $($setup.Name)"
    Check ((Run $setup.FullName $quiet) -eq 0) 'terpasang tanpa hak administrator'
    $exe = Join-Path $app 'KasirStok.exe'
    Check (Test-Path $exe) 'programnya ada'
    Check (((Get-ChildItem $prep -Recurse -File).Name | Sort-Object) -join ',' -eq 'BACA-DULU.txt,CARA-IMPOR.txt,contoh-barang.csv,contoh-barang.xlsx') 'folder Preparation hanya berisi petunjuk dan contoh'
    foreach ($license in 'MIT.txt', 'LGPL-3.0.txt', 'GPL-3.0.txt', 'OFL.txt', 'miniz.txt') { Check (Test-Path (Join-Path $app "licenses\$license")) "lisensi $license ikut" }

    # seolah komputernya belum punya Qt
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
    Check ($report -contains 'tls schannel') 'sambungan aman lewat Windows'
    $wanted = if (Test-Path (Join-Path $root 'google-client.json')) { 'google ada' } else { 'google tidak ada' }
    Check ($report -contains $wanted) "Google Sheets: $wanted"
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
    Set-Content (Join-Path $prep 'contoh-barang.csv') 'barang saya sendiri'
    Check ((Run $setup.FullName $quiet) -eq 0) 'pasang ulang di atasnya'
    Check ((Get-FileHash (Join-Path $data 'KasirStok.db')).Hash -eq $before) 'datanya tidak berubah'
    Check ((Get-Content (Join-Path $prep 'BACA-DULU.txt')) -eq 'catatan saya sendiri') 'isi folder Preparation tidak ditimpa'
    Check ((Get-Content (Join-Path $prep 'contoh-barang.csv')) -eq 'barang saya sendiri') 'file contoh yang sudah diisi tidak ditimpa'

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

    foreach ($version in '0.1.0', '0.2.0') {
        $old = Join-Path $root "dist\KasirStok-$version-setup.exe"
        if (-not (Test-Path $old) -or $setup.FullName -eq $old) { continue }
        Write-Host "Memperbarui dari $version"
        $shop = Join-Path $work "toko-$version"; $env:KASIRSTOK_DATA_DIR = $shop
        $log = Join-Path $shop 'log\kasirstok.log'; $db = Join-Path $shop 'KasirStok.db'
        Check ((Run $old $quiet) -eq 0) "$version terpasang"
        Check ((Run $exe @('--smoke')) -eq 0) "$version membuat toko dan penjualan"
        Set-Content (Join-Path $prep 'BACA-DULU.txt') 'catatan saya sendiri'
        Remove-Item (Join-Path $prep 'CARA-IMPOR.txt') -ErrorAction SilentlyContinue
        Check ((Run $setup.FullName $quiet) -eq 0) "$($setup.Name) dipasang di atasnya"
        Check ((Get-Item $exe).VersionInfo.ProductVersion -like "$($setup.Name.Split('-')[1])*") 'programnya versi baru'
        Remove-Item $log -ErrorAction SilentlyContinue
        $p = Start-Process -FilePath $exe -PassThru
        Check (Wait-Log $log 'Siap dalam') "data $version terbuka"
        Close-App $p
        Check ((Get-Content (Join-Path $prep 'BACA-DULU.txt')) -eq 'catatan saya sendiri') 'file yang sudah diubah tidak ditimpa'
        Check (Test-Path (Join-Path $prep 'CARA-IMPOR.txt')) 'petunjuk yang belum ada ditambahkan'

        # susunan data 0.2.0 sama dengan yang sekarang, jadi hanya 0.1.0 yang dicadangkan dulu dan menolak data baru
        $copies = @(Get-ChildItem (Join-Path $shop 'cadangan') -Filter 'sebelum-pembaruan_*.db').Count
        $before = (Get-FileHash $db).Hash
        Check ((Run $old $quiet) -eq 0) "$version dipasang lagi"
        Remove-Item $log
        $p = Start-Process -FilePath $exe -PassThru
        if ($version -eq '0.1.0') {
            Check ($copies -eq 1) 'data lama dicadangkan dulu'
            $refused = Wait-Log $log 'tidak bisa dibuka'
            Close-App $p
            Check ($refused -and (Get-FileHash $db).Hash -eq $before) "$version menolak data yang lebih baru dan tidak mengubahnya"
        } else {
            Check ($copies -eq 0) 'susunan datanya tetap'
            Check (Wait-Log $log 'Siap dalam') "datanya masih bisa dibuka $version"
            Close-App $p
        }
        [void](Run (Join-Path $app 'unins000.exe') @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'))
        foreach ($i in 1..50) { if (-not (Test-Path $exe)) { break }; Start-Sleep -Milliseconds 100 }
    }
}
finally {
    if ((Test-Path $key) -and (Test-Path (Join-Path $app 'unins000.exe'))) { [void](Run (Join-Path $app 'unins000.exe') @('/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART')) }
    if ($path) { $env:PATH = $path }
    Remove-Item env:KASIRSTOK_DATA_DIR -ErrorAction SilentlyContinue
    if (Test-Path $work) { Remove-Item -Recurse -Force $work -ErrorAction SilentlyContinue }
}
if ($failures) { Write-Host "$failures pemeriksaan gagal."; exit 1 }
Write-Host 'Semua pemeriksaan lulus.'
exit 0
