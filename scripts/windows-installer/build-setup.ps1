[CmdletBinding()]
param(
    [string]$Version = '',
    [string]$OutputDir = '',
    [string]$BuildDir = '',
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

$root = Get-ProjectRoot
if (!$Version) { $Version = Get-VexoVersion -Root $root }
if ($Version -notmatch '^\d+\.\d+\.\d+$') { throw "Invalid version: $Version" }
if (!$OutputDir) { $OutputDir = Join-Path $root 'out/tools' }
if (!$BuildDir) { $BuildDir = Join-Path $root 'out/setup-build' }
$sourceDir = Join-Path $PSScriptRoot 'setup'
$icon = Join-Path $root 'images/appicon.ico'
$license = Join-Path $root 'LICENSE.txt'
$sevenZipR = & (Join-Path $PSScriptRoot 'fetch-7zr.ps1')

$setupOut = Join-Path $OutputDir 'setup.exe'
$uninstallOut = Join-Path $OutputDir 'uninstall.exe'
$inputs = @(Get-ChildItem -LiteralPath $sourceDir -File -Recurse) + @(
    (Get-Item -LiteralPath (Join-Path $root 'src/shell/windows_registration.h')),
    (Get-Item -LiteralPath $icon),
    (Get-Item -LiteralPath $license),
    (Get-Item -LiteralPath $sevenZipR),
    (Get-Item -LiteralPath $PSCommandPath),
    (Get-Item -LiteralPath (Join-Path $PSScriptRoot 'common.ps1')),
    (Get-Item -LiteralPath (Join-Path $PSScriptRoot 'fetch-7zr.ps1'))
)
$stampKey = "setup2|$Version|" + (($inputs | Sort-Object FullName | ForEach-Object {
    "$($_.FullName):$((Get-FileHash -LiteralPath $_.FullName -Algorithm SHA256).Hash)"
}) -join '|')
$stamp = "$setupOut.stamp"
if (!$Force -and (Test-Path -LiteralPath $setupOut) -and (Test-Path -LiteralPath $uninstallOut) -and
    (Test-Path -LiteralPath $stamp) -and ((Get-Content -LiteralPath $stamp -Raw) -eq $stampKey)) {
    Write-Host "Using existing setup.exe / uninstall.exe ($Version)"
    return $setupOut
}

$vcvars = Get-VcVars64
Remove-Tree -Path $BuildDir
New-Item -ItemType Directory -Force -Path $BuildDir | Out-Null
New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null

Copy-Item -LiteralPath $icon -Destination (Join-Path $BuildDir 'appicon.ico') -Force
Copy-Item -LiteralPath (Join-Path $sourceDir 'setup.manifest') -Destination (Join-Path $BuildDir 'setup.manifest') -Force
Copy-Item -LiteralPath $license -Destination (Join-Path $BuildDir 'LICENSE.txt') -Force
Copy-Item -LiteralPath $sevenZipR -Destination (Join-Path $BuildDir '7zr.exe') -Force

$template = Get-Content -LiteralPath (Join-Path $sourceDir 'setup.rc.in') -Raw
function New-RcFile([string]$FileName, [string]$ExtraResources, [string]$OriginalName) {
    $rc = $template.Replace('@EXTRA_RESOURCES@', $ExtraResources)
    $rc = $rc.Replace('@ORIGINAL_FILENAME@', $OriginalName)
    $rc = $rc.Replace('@VERSION_COMMA@', (ConvertTo-VersionComma $Version)).Replace('@VERSION@', $Version)
    [IO.File]::WriteAllText((Join-Path $BuildDir $FileName), $rc, [Text.UTF8Encoding]::new($false))
}
New-RcFile 'setup.rc' "100 RCDATA `"LICENSE.txt`"`r`n101 RCDATA `"7zr.exe`"" 'Vexo-Setup.exe'
New-RcFile 'uninstall.rc' '' 'uninstall.exe'
$versionHeader = "#pragma once`r`n#define VEXO_VERSION_STRING L`"$Version`"`r`n"
[IO.File]::WriteAllText((Join-Path $BuildDir 'version_generated.h'), $versionHeader, [Text.UTF8Encoding]::new($false))

$sources = @('main.cpp', 'util.cpp', 'registry.cpp', 'install.cpp', 'ui.cpp') |
    ForEach-Object { '"' + (Join-Path $sourceDir $_) + '"' }
$clSources = $sources -join ' '
$libs = 'user32.lib gdi32.lib shell32.lib shlwapi.lib advapi32.lib ole32.lib oleaut32.lib uuid.lib comctl32.lib'
$script = @"
set VSLANG=1033
cd /d "$BuildDir"
rc /nologo /fo setup.res setup.rc
if errorlevel 1 exit /b 1
rc /nologo /fo uninstall.res uninstall.rc
if errorlevel 1 exit /b 1
cl /nologo /std:c++17 /EHsc /MT /O2 /Gy /utf-8 /W4 /DUNICODE /D_UNICODE /I"$BuildDir" /I"$sourceDir" $clSources /Fo"$BuildDir\\" /c
if errorlevel 1 exit /b 1
link /nologo /SUBSYSTEM:WINDOWS /MANIFEST:NO /OPT:REF /OPT:ICF /INCREMENTAL:NO /OUT:"setup.exe" main.obj util.obj registry.obj install.obj ui.obj setup.res $libs
if errorlevel 1 exit /b 1
link /nologo /SUBSYSTEM:WINDOWS /MANIFEST:NO /OPT:REF /OPT:ICF /INCREMENTAL:NO /OUT:"uninstall.exe" main.obj util.obj registry.obj install.obj ui.obj uninstall.res $libs
if errorlevel 1 exit /b 1
"@
Invoke-VcScript -VcVars $vcvars -Script $script

foreach ($name in @('setup.exe', 'uninstall.exe')) {
    if (!(Test-Path -LiteralPath (Join-Path $BuildDir $name))) { throw "$name was not produced" }
    Copy-Item -LiteralPath (Join-Path $BuildDir $name) -Destination (Join-Path $OutputDir $name) -Force
}
[IO.File]::WriteAllText($stamp, $stampKey, [Text.Encoding]::ASCII)
$info = Get-Item -LiteralPath $setupOut
$uninfo = Get-Item -LiteralPath $uninstallOut
Write-Host "Built $($info.FullName) ($($info.Length) bytes) and $($uninfo.Name) ($($uninfo.Length) bytes), version $Version"
return $setupOut
