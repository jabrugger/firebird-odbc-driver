# Installs, upgrades and removes the driver. Changes the machine: run only on a disposable one.
param(
    [Parameter(Mandatory)][string]$Setup,
    [Parameter(Mandatory)][string]$Driver64,
    [Parameter(Mandatory)][string]$Driver32,
    [string]$PreviousSetup,   # an older build of this same installer
    [string]$Repository = 'FirebirdSQL/firebird-odbc-driver'
)
$ErrorActionPreference = 'Stop'
$name = 'Firebird ODBC Driver'
$dsn = 'FbUpgradeTest'
$views = 'SOFTWARE', 'SOFTWARE\WOW6432Node'
$work = Join-Path ([IO.Path]::GetTempPath()) 'fb-installer-test'
New-Item -ItemType Directory -Force $work | Out-Null

function Invoke-Checked([string]$File, [string[]]$Arguments) {
    $p = Start-Process $File -ArgumentList $Arguments -Wait -PassThru
    if ($p.ExitCode -ne 0) { throw "$File failed with exit code $($p.ExitCode)" }
}
function Get-Entries {
    'HKLM:\SOFTWARE\Microsoft\Windows\CurrentVersion\Uninstall\*',
    'HKLM:\SOFTWARE\WOW6432Node\Microsoft\Windows\CurrentVersion\Uninstall\*' |
        ForEach-Object { Get-ItemProperty $_ -ErrorAction SilentlyContinue } |
        Where-Object { $_.DisplayName -like 'Firebird*ODBC*' }
}
function Install-New {
    Invoke-Checked $Setup '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=$work\setup.log"
}
function Assert-Installed {
    foreach ($view in $views) {
        $key = "HKLM:\$view\ODBC\ODBCINST.INI\$name"
        if (-not (Test-Path $key)) { throw "Driver not registered in $view" }
        $version = (Get-ItemProperty $key).DriverODBCVer
        if ($version -ne '03.80') { throw "DriverODBCVer in $view is '$version'" }
    }
    foreach ($pair in @(@("$env:SystemRoot\System32\FirebirdODBC.dll", $Driver64), @("$env:SystemRoot\SysWOW64\FirebirdODBC.dll", $Driver32))) {
        if ((Get-FileHash $pair[0]).Hash -ne (Get-FileHash $pair[1]).Hash) { throw "$($pair[0]) is not the new driver" }
    }
    $entries = @(Get-Entries)
    if ($entries.Count -ne 1) { $entries | Format-List DisplayName, DisplayVersion | Out-Host; throw "Expected 1 uninstall entry, found $($entries.Count)" }
    # The server does not exist: the driver must load and fail on the network, not in the Driver
    # Manager. A child process does it so that this one never holds the DLL open.
    $probe = "try { [System.Data.Odbc.OdbcConnection]::new('DSN=$dsn').Open(); 'CONNECTED' } catch { `$_.Exception.Message }"
    $shell = if ($script:platform -eq '32-bit') { "$env:SystemRoot\SysWOW64\WindowsPowerShell\v1.0\powershell.exe" } else { 'pwsh' }
    $message = (& $shell -NoProfile -Command $probe) -join ' '
    if ($message -match 'CONNECTED|IM00[0-9]') { throw "Unexpected result: $message" }
    Write-Host "Driver loaded; connection failed as expected: $message"
}
function Uninstall-New {
    $entry = @(Get-Entries)[0]
    Invoke-Checked ($entry.UninstallString.Trim('"')) '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'
    Start-Sleep -Seconds 3
    if (Get-OdbcDriver -Name $name -ErrorAction SilentlyContinue) { throw 'Driver still registered after uninstall' }
    if (Test-Path "$env:SystemRoot\System32\FirebirdODBC.dll") { throw '64-bit DLL left behind' }
    if (Test-Path "$env:SystemRoot\SysWOW64\FirebirdODBC.dll") { throw '32-bit DLL left behind' }
    if (@(Get-Entries).Count -ne 0) { throw 'Uninstall entry left behind' }
}
function Get-DsnValues {
    $root = if ($script:platform -eq '32-bit') { 'SOFTWARE\WOW6432Node' } else { 'SOFTWARE' }
    $key = "HKLM:\$root\ODBC\ODBC.INI"
    $values = Get-ItemProperty "$key\$dsn" | Select-Object * -ExcludeProperty PS* | ConvertTo-Json -Compress
    # The DSN list holds the driver name the Driver Manager resolves.
    "$((Get-ItemProperty "$key\ODBC Data Sources").$dsn) $values"
}
# An installer that only ships the 32-bit driver can only own 32-bit DSNs.
function Add-TestDsn([string]$Platform = '64-bit') {
    $script:platform = $Platform
    Add-OdbcDsn -Name $dsn -DriverName $name -DsnType System -Platform $Platform `
        -SetPropertyValue 'Database=localhost/1:missing', 'User=SYSDBA'
    $script:dsnBefore = Get-DsnValues
    Write-Host "DSN: $script:dsnBefore"
}
function Assert-Dsn {
    $after = Get-DsnValues
    if ($after -ne $script:dsnBefore) { throw "DSN changed: $after" }
}

# The user turns pooling on for each driver, 64 and 32 bits, that is installed.
function Set-Pooling {
    $script:pooling = @{}
    foreach ($view in $views) {
        $key = "HKLM:\$view\ODBC\ODBCINST.INI\$name"
        if (-not (Test-Path $key)) { continue }
        $script:pooling[$key] = if ($view -eq 'SOFTWARE') { '120' } else { '45' }
        Set-ItemProperty $key CPTimeout $script:pooling[$key]
    }
}
function Assert-Pooling {
    foreach ($view in $views) {
        $key = "HKLM:\$view\ODBC\ODBCINST.INI\$name"
        $value = (Get-ItemProperty $key).PSObject.Properties['CPTimeout'].Value
        if ($value -ne $script:pooling[$key]) { throw "CPTimeout in $view is '$value' and not '$($script:pooling[$key])'" }
    }
}

function Get-Asset([string]$Tag, [string]$Pattern) {
    $dir = Join-Path $work $Tag
    gh release download $Tag --repo $Repository --pattern $Pattern --dir $dir --clobber
    if ($LASTEXITCODE) { throw "Download of $Tag failed" }
    $dir
}
function Install-OldInno([string]$Tag, [string]$Platform) {
    $dir = Get-Asset $Tag 'win_installers.zip'
    Expand-Archive "$dir\win_installers.zip" "$dir\files" -Force
    $old = Get-ChildItem "$dir\files" -Recurse -Filter "*_$Platform.exe" | Select-Object -First 1
    if (-not $old) { throw "No $Platform installer in $Tag" }
    Invoke-Checked $old.FullName '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'
}
function Install-OldMsi([string]$Tag, [string]$Platform) {
    $dir = Get-Asset $Tag "*win-$Platform.msi"
    $msi = Get-ChildItem $dir -Filter "*win-$Platform.msi" | Select-Object -First 1
    Invoke-Checked msiexec.exe '/i', "`"$($msi.FullName)`"", '/qn', '/norestart'
}
function Install-Manually {
    Copy-Item $Driver64 "$env:SystemRoot\System32\FirebirdODBC.dll"
    Copy-Item $Driver32 "$env:SystemRoot\SysWOW64\FirebirdODBC.dll"
    foreach ($view in @(@('SOFTWARE', 'System32'), @('SOFTWARE\WOW6432Node', 'SysWOW64'))) {
        $key = "HKLM:\$($view[0])\ODBC\ODBCINST.INI"
        New-Item "$key\$name" -Force | Out-Null
        foreach ($value in 'Driver', 'Setup') { Set-ItemProperty "$key\$name" $value "$env:SystemRoot\$($view[1])\FirebirdODBC.dll" }
        New-Item "$key\ODBC Drivers" -ErrorAction SilentlyContinue | Out-Null
        Set-ItemProperty "$key\ODBC Drivers" $name 'Installed'
    }
}

Write-Host '== Fresh install'
Install-New
Add-TestDsn
Assert-Installed
$pooling = @{}
Assert-Pooling      # off unless asked for
if ($PreviousSetup) {
    Write-Host '== An older version does not replace a newer one'
    $p = Start-Process $PreviousSetup -ArgumentList '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART', "/LOG=$work\older.log" -Wait -PassThru
    if ($p.ExitCode -eq 0) { throw 'The older version was installed over the newer one' }
    if (-not (Select-String -Path "$work\older.log" -Pattern 'newer version|más nueva' -Quiet)) { throw "The older version failed for another reason (exit code $($p.ExitCode))" }
    Assert-Installed
}
Uninstall-New
Remove-OdbcDsn -Name $dsn -DsnType System -Platform $script:platform

$origins = [ordered]@{
    '3.0.0 x64 (Inno Setup)'   = { Install-OldInno 'v3-0-0-release' 'x64' }
    '3.0.1 x64 (Inno Setup)'   = { Install-OldInno 'v3-0-1-release' 'x64' }
    '3.0.1 Win32 (Inno Setup)' = { Install-OldInno 'v3-0-1-release' 'Win32' }
    '3.5.0-rc1 x64 (MSI)'      = { Install-OldMsi 'v3.5.0-rc1' 'x64' }
    '3.5.0-rc1 x86 (MSI)'      = { Install-OldMsi 'v3.5.0-rc1' 'x86' }
    # rc1 does not replace a package of the same version, and all of 3.5.0 have the same
    '3.5.0-rc2 and rc1 x64 (MSI)' = {
        Install-OldMsi 'v3.5.0-rc2' 'x64'
        Install-OldMsi 'v3.5.0-rc1' 'x64'
        if (@(Get-Entries).Count -ne 2) { throw 'The two old packages are not installed side by side, so this tests nothing' }
    }
    '3.5.0 x64 (MSI)'          = { Install-OldMsi 'v3.5.0' 'x64' }
    '3.6.0 x64 (MSI)'          = { Install-OldMsi 'v3.6.0' 'x64' }
    '3.6.0 x86 (MSI)'          = { Install-OldMsi 'v3.6.0' 'x86' }
    'manual copy'              = { Install-Manually }
}
if ($PreviousSetup) {
    $origins['previous build of this installer'] = {
        Invoke-Checked $PreviousSetup '/VERYSILENT', '/SUPPRESSMSGBOXES', '/NORESTART'
    }
}
foreach ($origin in $origins.Keys) {
    Write-Host "== Upgrade from $origin"
    try {
        & $origins[$origin]
        Add-TestDsn $(if ($origin -match 'Win32|x86') { '32-bit' } else { '64-bit' })
        Set-Pooling
        Install-New
        Assert-Installed
        Assert-Dsn
        Assert-Pooling
        Uninstall-New
        Remove-OdbcDsn -Name $dsn -DsnType System -Platform $script:platform
        Write-Host "PASS: $origin"
    }
    catch {
        # Later scenarios would start from a dirty machine, so stop here.
        Get-Content "$work\setup.log" -Tail 60 -ErrorAction SilentlyContinue
        throw "FAIL: upgrade from ${origin}: $_"
    }
}
