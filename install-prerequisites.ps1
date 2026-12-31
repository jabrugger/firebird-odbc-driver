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

Set-PSRepository -Name PSGallery -InstallationPolicy Trusted

Install-PackageProvider -Name NuGet -MinimumVersion 2.8.5.201 -Force -Scope CurrentUser -ForceBootstrap -ErrorAction Continue

if (-not $IsWindows) {
    Register-PackageSource -Name 'NuGet' -Location 'https://api.nuget.org/v3/index.json' -ProviderName NuGet -Force
}

# A download can arrive damaged, and one is enough to fail the whole job.
function Install-WithRetry([scriptblock]$Install, [int]$Attempts = 3, [int]$DelaySeconds = 5) {
    for ($attempt = 1; ; $attempt++) {
        try {
            & $Install
            return
        }
        catch {
            if ($attempt -ge $Attempts) { throw }
            Write-Warning "Attempt $attempt of $Attempts failed: $_"
            Start-Sleep -Seconds $DelaySeconds
        }
    }
}

Install-WithRetry { Install-Module -Name PSFirebird -MinimumVersion 1.2.1 -Force -AllowClobber -Scope CurrentUser -Repository PSGallery -ErrorAction Stop }
Install-WithRetry { Install-Module -Name InvokeBuild -Force -Scope CurrentUser -ErrorAction Stop }
