; Firebird ODBC Driver installer (Inno Setup 6). Community fork.
; Build: ISCC /DAppVersion=4.0.0 /DArch=x64 /DDriverPath=... /DDriverPathX86=... FirebirdODBC.iss
#ifndef AppVersion
  #error AppVersion is required
#endif
#ifndef Arch
  #define Arch "x64"
#endif
#ifndef NumericVersion
  #define NumericVersion "4.0.0.0"
#endif
#ifndef OutputName
  #define OutputName "firebird-odbc-driver-" + AppVersion + "-win-" + Arch
#endif

#define DriverName "Firebird ODBC Driver"
#define DllName "FirebirdODBC.dll"
; UpgradeCodes of the MSI packages published since 3.5.0, which this installer replaces.
#define MsiX64 "{A7F3E2B1-4C5D-6E7F-8A9B-0C1D2E3F4A5B}"
#define MsiX86 "{D1A2B3C4-5E6F-7A8B-9C0D-1E2F3A4B5C6D}"
#define MsiArm64 "{E2B3C4D5-6F7A-8B9C-0D1E-2F3A4B5C6D7E}"

[Setup]
; The 3.0.x installers had no AppId, so Inno Setup used their AppName. Keeping that
; value makes this installer update them in place instead of adding a second entry.
AppId=Firebird ODBC Driver 3
AppName={#DriverName}
AppVersion={#AppVersion}
AppPublisher=Jorge Andrés Brugger
AppPublisherURL=https://github.com/jabrugger/firebird-odbc-driver
AppSupportURL=https://github.com/jabrugger/firebird-odbc-driver/issues
AppUpdatesURL=https://github.com/jabrugger/firebird-odbc-driver/releases
VersionInfoVersion={#NumericVersion}
DefaultDirName={autopf}\Firebird\Firebird_ODBC
DisableDirPage=yes
DisableProgramGroupPage=yes
PrivilegesRequired=admin
LicenseFile=..\Install\IDPLicense.txt
OutputBaseFilename={#OutputName}
Compression=lzma2
SolidCompression=yes
WizardStyle=modern
#if Arch == "x64"
ArchitecturesAllowed=x64compatible
ArchitecturesInstallIn64BitMode=x64compatible
#elif Arch == "arm64"
ArchitecturesAllowed=arm64
ArchitecturesInstallIn64BitMode=arm64
#endif

[Languages]
Name: "en"; MessagesFile: "compiler:Default.isl"
Name: "es"; MessagesFile: "compiler:Languages\Spanish.isl"

[CustomMessages]
en.MsiRemovalFailed=The previous MSI installation could not be removed (code %1). Uninstall it and run this setup again.
es.MsiRemovalFailed=No se pudo quitar la instalación MSI anterior (código %1). Desinstálela y vuelva a ejecutar este instalador.
en.OldRemovalFailed=The previous 32-bit installation could not be removed (code %1). Uninstall it and run this setup again.
es.OldRemovalFailed=No se pudo quitar la instalación anterior de 32 bits (código %1). Desinstálela y vuelva a ejecutar este instalador.
en.UseX64Setup=The 64-bit driver is installed. Please run the x64 setup instead.
es.UseX64Setup=El driver de 64 bits está instalado. Ejecute el instalador x64.
en.NewerInstalled=A newer version of the driver is installed (%1). To go back to this one, uninstall it first.
es.NewerInstalled=Hay instalada una versión más nueva del driver (%1). Para volver a esta, desinstale primero la otra.

[Files]
Source: "..\Install\IDPLicense.txt"; DestDir: "{app}"
Source: "{#DriverPath}"; DestDir: "{sys}"; DestName: "{#DllName}"; Flags: ignoreversion restartreplace uninsrestartdelete
#if Arch == "x64"
Source: "{#DriverPathX86}"; DestDir: "{syswow64}"; DestName: "{#DllName}"; Flags: ignoreversion restartreplace uninsrestartdelete 32bit
#endif

[Registry]
#sub DriverKeys
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; Flags: uninsdeletekey; ValueType: string; ValueName: "Driver"; ValueData: "{#Folder}\{#DllName}"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "Setup"; ValueData: "{#Folder}\{#DllName}"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "APILevel"; ValueData: "1"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "ConnectFunctions"; ValueData: "YYY"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "DriverODBCVer"; ValueData: "03.80"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "FileUsage"; ValueData: "0"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\{#DriverName}"; ValueType: string; ValueName: "SQLLevel"; ValueData: "1"
Root: {#View}; Subkey: "SOFTWARE\ODBC\ODBCINST.INI\ODBC Drivers"; ValueType: string; ValueName: "{#DriverName}"; ValueData: "Installed"; Flags: uninsdeletevalue
#endsub
#define View
#define Folder
#if Arch == "x86"
  #expr View = "HKLM32", Folder = "{sys}", DriverKeys
#else
  #expr View = "HKLM64", Folder = "{sys}", DriverKeys
#endif
#if Arch == "x64"
  #expr View = "HKLM32", Folder = "{syswow64}", DriverKeys
#endif

[Code]
function MsiEnumRelatedProducts(UpgradeCode: String; Reserved, Index: Cardinal; ProductCode: String): Cardinal;
  external 'MsiEnumRelatedProductsW@msi.dll stdcall';

function FindMsi(UpgradeCode: String; var ProductCode: String): Boolean;
begin
  SetLength(ProductCode, 38);
  Result := MsiEnumRelatedProducts(UpgradeCode, 0, 0, ProductCode) = 0;
end;

function RemoveMsi(UpgradeCode: String; var NeedsRestart: Boolean): String;
var
  ProductCode, Previous: String;
  Code: Integer;
begin
  Result := '';
  Previous := '';
  // The candidates of 3.5.0 have the same version number, so several can be installed at once
  while (Result = '') and FindMsi(UpgradeCode, ProductCode) do
  begin
    Log('Removing MSI product ' + ProductCode);
    Code := 0;
    if (ProductCode = Previous)
       or not Exec(ExpandConstant('{sys}\msiexec.exe'), '/x ' + ProductCode + ' /qn /norestart', '',
                   SW_HIDE, ewWaitUntilTerminated, Code)
       or ((Code <> 0) and (Code <> 3010)) then
      Result := FmtMessage(CustomMessage('MsiRemovalFailed'), [IntToStr(Code)])
    else if Code = 3010 then
      NeedsRestart := True;
    Previous := ProductCode;
  end;
end;

// CPTimeout turns on connection pooling. The user sets it, and removing an old version deletes it.
#define DriverKey "SOFTWARE\ODBC\ODBCINST.INI\" + DriverName
var
  CPTimeout64, CPTimeout32: String;

procedure SaveCPTimeout;
begin
  if IsWin64 then RegQueryStringValue(HKLM64, '{#DriverKey}', 'CPTimeout', CPTimeout64);
  RegQueryStringValue(HKLM32, '{#DriverKey}', 'CPTimeout', CPTimeout32);
end;

// Only where this setup has registered the driver
procedure CurStepChanged(CurStep: TSetupStep);
begin
  if CurStep <> ssPostInstall then exit;
  if (CPTimeout64 <> '') and RegKeyExists(HKLM64, '{#DriverKey}') then
    RegWriteStringValue(HKLM64, '{#DriverKey}', 'CPTimeout', CPTimeout64);
  if (CPTimeout32 <> '') and RegKeyExists(HKLM32, '{#DriverKey}') then
    RegWriteStringValue(HKLM32, '{#DriverKey}', 'CPTimeout', CPTimeout32);
end;

#define OldEntry "SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\Firebird ODBC Driver 3_is1"

#if Arch == "x64"
// The 3.0.x Win32 setup on 64-bit Windows lives in the 32-bit registry view, so it is not
// updated in place. Left installed, uninstalling it later would delete the new 32-bit DLL.
function RemoveOld32: String;
var
  Command: String;
  Code: Integer;
begin
  Result := '';
  if not RegQueryStringValue(HKLM32, '{#OldEntry}', 'UninstallString', Command) then exit;
  Log('Removing 32-bit Inno Setup installation: ' + Command);
  if not Exec(RemoveQuotes(Command), '/VERYSILENT /SUPPRESSMSGBOXES /NORESTART', '',
              SW_HIDE, ewWaitUntilTerminated, Code) or (Code <> 0) then
    Result := FmtMessage(CustomMessage('OldRemovalFailed'), [IntToStr(Code)]);
end;
#endif

// Builds of the same version only differ in the fourth number, which does not count here.
function NewerInstalled: String;
var
  Installed, Mine: Int64;
  Version: String;
begin
  Result := '';
  if GetPackedVersion(ExpandConstant('{sys}\{#DllName}'), Installed) and StrToVersion('{#NumericVersion}', Mine)
     and (Installed div 65536 > Mine div 65536) then
  begin
    GetVersionNumbersString(ExpandConstant('{sys}\{#DllName}'), Version);
    Result := FmtMessage(CustomMessage('NewerInstalled'), [Version]);
  end;
end;

// Runs before any file is copied: removing the MSI afterwards would delete the new driver.
function PrepareToInstall(var NeedsRestart: Boolean): String;
#if Arch == "x86"
var
  ProductCode: String;
#endif
begin
  Result := NewerInstalled;
  if Result <> '' then exit;
  SaveCPTimeout;
#if Arch == "x64"
  Result := RemoveMsi('{#MsiX64}', NeedsRestart);
  if Result = '' then Result := RemoveMsi('{#MsiX86}', NeedsRestart);
  if Result = '' then Result := RemoveOld32;
#elif Arch == "arm64"
  Result := RemoveMsi('{#MsiArm64}', NeedsRestart);
#else
  // The x64 MSI also carries the 32-bit driver; removing it would drop the 64-bit one.
  if FindMsi('{#MsiX64}', ProductCode) or (IsWin64 and RegKeyExists(HKLM64, '{#OldEntry}')) then
    Result := CustomMessage('UseX64Setup')
  else
    Result := RemoveMsi('{#MsiX86}', NeedsRestart);
#endif
end;
