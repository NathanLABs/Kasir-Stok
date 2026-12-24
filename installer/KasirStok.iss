; Installer Kasir Stok. Dibuat lewat build-installer.ps1, yang mengisi Version dan AppDir.
#ifndef Version
  #error Jalankan installer/build-installer.ps1
#endif

#define Author "Nathan William Tjang"
#define Home "https://github.com/NathanLABs/Kasir-Stok"

[Setup]
AppId={{6F0B9E52-3C1D-4E0B-9C7A-2D5B8A4E71C3}
AppName=Kasir Stok
AppVersion={#Version}
AppVerName=Kasir Stok {#Version}
AppPublisher={#Author}
AppPublisherURL={#Home}
AppSupportURL={#Home}/issues
AppUpdatesURL={#Home}/releases
AppCopyright=© 2026 {#Author}
VersionInfoVersion={#Version}
; Untuk akun yang sedang dipakai saja, jadi tidak perlu hak administrator.
PrivilegesRequired=lowest
DefaultDirName={autopf}\Kasir Stok
DisableProgramGroupPage=yes
DisableWelcomePage=no
UsePreviousTasks=yes
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
MinVersion=10.0.17763
; Tanda yang dibuat aplikasinya selama berjalan (lihat src/app/main.cpp).
AppMutex=KasirStok.Berjalan
CloseApplications=yes
SetupIconFile=..\resources\icon\kasirstok.ico
UninstallDisplayIcon={app}\KasirStok.exe
UninstallDisplayName=Kasir Stok
WizardStyle=modern
Compression=lzma2/max
SolidCompression=yes
OutputDir=..\dist
OutputBaseFilename=KasirStok-{#Version}-setup

[Languages]
Name: "id"; MessagesFile: "Indonesian.isl"
Name: "en"; MessagesFile: "compiler:Default.isl"

[Messages]
id.WelcomeLabel2=[name/ver] akan dipasang di komputer ini.%n%nAplikasi ini gratis. Dibuat oleh {#Author}.%n%nTutup dulu aplikasi lain sebelum melanjutkan.
en.WelcomeLabel2=This will install [name/ver] on your computer.%n%nThis app is free. Made by {#Author}.%n%nPlease close other applications before you continue.

[CustomMessages]
id.DataStays=Kasir Stok sudah dihapus. Data tokomu tidak ikut terhapus dan masih ada di:%n%n%1%n%nHapus sendiri folder itu kalau datanya memang tidak diperlukan lagi.
en.DataStays=Kasir Stok was removed. Your shop's data was not deleted and is still in:%n%n%1%n%nDelete that folder yourself if you no longer need the data.

[Tasks]
Name: "desktopicon"; Description: "{cm:CreateDesktopIcon}"; GroupDescription: "{cm:AdditionalIcons}"

[InstallDelete]
; Berkas dari versi lama yang mungkin tidak dipakai lagi. Data toko ada di folder lain.
Type: filesandordirs; Name: "{app}\plugins"
Type: files; Name: "{app}\*.dll"

[Files]
Source: "{#AppDir}\*"; DestDir: "{app}"; Flags: ignoreversion recursesubdirs createallsubdirs
Source: "..\Preparation\*"; DestDir: "{code:PreparationDir}"; Flags: onlyifdoesntexist uninsneveruninstall recursesubdirs createallsubdirs

[Icons]
Name: "{autoprograms}\Kasir Stok"; Filename: "{app}\KasirStok.exe"
Name: "{autodesktop}\Kasir Stok"; Filename: "{app}\KasirStok.exe"; Tasks: desktopicon

[Run]
Filename: "{app}\KasirStok.exe"; Description: "{cm:LaunchProgram,Kasir Stok}"; Flags: nowait postinstall skipifsilent

[Code]
// Tempat menaruh gambar QRIS dan logo sebelum pengaturan awal. /PREPDIR= dipakai oleh check-install.ps1.
function PreparationDir(Param: String): String;
begin
  Result := ExpandConstant('{param:PREPDIR|{userdocs}\Kasir Stok\Preparation}');
end;

procedure CurUninstallStepChanged(CurUninstallStep: TUninstallStep);
var
  Data: String;
begin
  Data := ExpandConstant('{localappdata}\KasirStok');
  if (CurUninstallStep = usPostUninstall) and DirExists(Data) and not UninstallSilent() then
    MsgBox(FmtMessage(CustomMessage('DataStays'), [Data]), mbInformation, MB_OK);
end;
