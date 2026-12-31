<#
.Synopsis
    Install prerequisites for building and testing the Firebird ODBC Driver.

.Description
    Installs required PowerShell modules: PSFirebird and InvokeBuild.
    This script must be separate from the Invoke-Build script because
    it installs Invoke-Build itself.
#>

[CmdletBinding()]
param()

$ErrorActionPreference = 'Stop'

# The network can fail for a moment or a download can arrive damaged, and one time is
# enough to fail the whole job.
function Invoke-WithRetry([scriptblock]$Action, [int]$Attempts = 3, [int]$DelaySeconds = 10) {
    for ($attempt = 1; ; $attempt++) {
        try {
            & $Action
            return
        }
        catch {
            if ($attempt -ge $Attempts) { throw }
            Write-Warning "Attempt $attempt of $Attempts failed: $_"
            Start-Sleep -Seconds $DelaySeconds
        }
    }
}

Invoke-WithRetry {
    # PowerShell leaves the gallery out if it can't be reached the first time
    if (-not (Get-PSRepository -Name PSGallery -ErrorAction SilentlyContinue)) {
        Register-PSRepository -Default -ErrorAction Stop
    }
    Set-PSRepository -Name PSGallery -InstallationPolicy Trusted -ErrorAction Stop
}

Install-PackageProvider -Name NuGet -MinimumVersion 2.8.5.201 -Force -Scope CurrentUser -ForceBootstrap -ErrorAction Continue

if (-not $IsWindows) {
    Invoke-WithRetry { Register-PackageSource -Name 'NuGet' -Location 'https://api.nuget.org/v3/index.json' -ProviderName NuGet -Force -ErrorAction Stop }
}

Invoke-WithRetry { Install-Module -Name PSFirebird -MinimumVersion 1.2.1 -Force -AllowClobber -Scope CurrentUser -Repository PSGallery -ErrorAction Stop }
Invoke-WithRetry { Install-Module -Name InvokeBuild -Force -Scope CurrentUser -ErrorAction Stop }
