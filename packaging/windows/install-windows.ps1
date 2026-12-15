#Requires -Version 5.1
[CmdletBinding()]
param(
    [string]$InstallDir = (Join-Path $env:LOCALAPPDATA 'Programs\mmcw')
)

$ErrorActionPreference = 'Stop'
$source = Join-Path $PSScriptRoot 'mmcw.exe'
if (-not (Test-Path -LiteralPath $source)) {
    throw "mmcw.exe was not found next to this script."
}

New-Item -ItemType Directory -Force -Path $InstallDir | Out-Null
$target = Join-Path $InstallDir 'mmcw.exe'
Copy-Item -LiteralPath $source -Destination $target -Force

$userPath = [Environment]::GetEnvironmentVariable('Path', 'User')
if ($null -eq $userPath) {
    $userPath = ''
}
$entries = @($userPath -split ';' | Where-Object { $_ -ne '' })
$alreadyPresent = $false
foreach ($entry in $entries) {
    if ([string]::Equals($entry.TrimEnd('\'), $InstallDir.TrimEnd('\'),
            [StringComparison]::OrdinalIgnoreCase)) {
        $alreadyPresent = $true
        break
    }
}

if (-not $alreadyPresent) {
    $newPath = (@($entries) + $InstallDir) -join ';'
    [Environment]::SetEnvironmentVariable('Path', $newPath, 'User')
    $env:Path = "$env:Path;$InstallDir"
    Write-Host "Added $InstallDir to the user PATH."
} else {
    Write-Host "$InstallDir is already on the user PATH."
}

Write-Host ""
Write-Host "Installed mmcw to: $InstallDir"
Write-Host "Restart the terminal, then try:"
Write-Host "  mmcw version"
Write-Host "  mmcw new hello"
Write-Host ""
Write-Host "A C compiler (gcc/g++) must be on PATH for 'mmcw run'."
& $target version
