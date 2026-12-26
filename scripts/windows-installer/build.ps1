[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Source,
    [string]$OutputDir = '',
    [string]$Version = '',
    [string]$SetupExe = '',
    [string]$UninstallExe = '',
    [switch]$Force,
    [switch]$KeepWork
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

$root = Get-ProjectRoot
if (!$Version) { $Version = Get-VexoVersion -Root $root }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Invalid version: $Version" }
if (!(Test-Path -LiteralPath $Source)) { throw "Release folder not found: $Source" }
$sourceDir = (Resolve-Path -LiteralPath $Source).Path
if (!(Test-Path -LiteralPath (Join-Path $sourceDir 'vexo.exe') -PathType Leaf)) {
    throw "Missing vexo.exe in release folder: $sourceDir"
}
if (!$OutputDir) { $OutputDir = Join-Path $root 'out/installer' }
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$OutputDir = (Resolve-Path -LiteralPath $OutputDir).Path

$sevenZip = Get-SevenZip
if (!$SetupExe) {
    $SetupExe = & (Join-Path $PSScriptRoot 'build-setup.ps1') -Version $Version -Force:$Force
}
$SetupExe = (Resolve-Path -LiteralPath $SetupExe).Path
if (!$UninstallExe) { $UninstallExe = Join-Path (Split-Path -Parent $SetupExe) 'uninstall.exe' }
$UninstallExe = (Resolve-Path -LiteralPath $UninstallExe).Path

$buildRoot = Join-Path $root 'out/installer-build'
Remove-Tree -Path $buildRoot
$payload = Join-Path $buildRoot 'payload'
New-Item -ItemType Directory -Force -Path $payload | Out-Null

Get-ChildItem -LiteralPath $sourceDir -Force | ForEach-Object {
    Copy-Item -LiteralPath $_.FullName -Destination $payload -Recurse -Force
}
Copy-Item -LiteralPath $UninstallExe -Destination (Join-Path $payload 'uninstall.exe') -Force

$noticesDir = Join-Path $payload 'licenses'
New-Item -ItemType Directory -Force -Path $noticesDir | Out-Null
Copy-Item -LiteralPath (Join-Path $PSScriptRoot 'THIRD-PARTY-NOTICES.txt') -Destination (Join-Path $payload 'THIRD-PARTY-NOTICES.txt') -Force
Copy-Item -LiteralPath (Join-Path $PSScriptRoot '7zip-license.txt') -Destination (Join-Path $noticesDir '7-Zip.txt') -Force

if (!(Test-Path -LiteralPath (Join-Path $payload 'vexo.exe') -PathType Leaf) -or
    !(Test-Path -LiteralPath (Join-Path $payload 'uninstall.exe') -PathType Leaf)) {
    throw 'Staged payload is incomplete'
}

# The archive contains the real application files at its root. It is appended
# to the setup stub; the stub's embedded 7zr extracts these files directly into
# the selected installation directory.
$archive = Join-Path $buildRoot 'payload.7z'
$log = Join-Path $buildRoot '7z.log'
$archiveArgs = @(
    'a', '-t7z', '-mx=9', '-ms=on', '-m0=BCJ2',
    '-m1=LZMA:d=96m:fb=273:mc=1000',
    '-m2=LZMA:d=8m:fb=273:lc=0:lp=2',
    '-m3=LZMA:d=8m:fb=273:lc=0:lp=2',
    '-mb0:1', '-mb0s1:2', '-mb0s2:3',
    $archive, '*'
)
Push-Location -LiteralPath $payload
try {
    & $sevenZip @archiveArgs *> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log | Out-Host
        throw '7-Zip compression failed'
    }
    & $sevenZip t $archive *>> $log
    if ($LASTEXITCODE -ne 0) {
        Get-Content -LiteralPath $log | Out-Host
        throw '7-Zip archive validation failed'
    }
} finally {
    Pop-Location
}

$installer = Join-Path $OutputDir "Vexo-$Version-Windows-x64-Release-Installer.exe"
Remove-Item -LiteralPath $installer -Force -ErrorAction SilentlyContinue
$output = [IO.File]::Open($installer, [IO.FileMode]::Create, [IO.FileAccess]::Write, [IO.FileShare]::None)
try {
    foreach ($part in @($SetupExe, $archive)) {
        $input = [IO.File]::OpenRead($part)
        try { $input.CopyTo($output, 1024 * 1024) } finally { $input.Dispose() }
    }
} finally {
    $output.Dispose()
}

& $sevenZip t $installer *> $log
if ($LASTEXITCODE -ne 0) {
    Get-Content -LiteralPath $log | Out-Host
    throw 'Self-extracting installer validation failed'
}

$info = Get-Item -LiteralPath $installer
$hash = (Get-FileHash -LiteralPath $installer -Algorithm SHA256).Hash
Write-Host "Built $($info.FullName)"
Write-Host "  size:   $($info.Length) bytes"
Write-Host "  sha256: $hash"
if (!$KeepWork) { Remove-Tree -Path $buildRoot }
return $installer
