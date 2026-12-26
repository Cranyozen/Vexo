function Get-ProjectRoot {
    return (Resolve-Path (Join-Path $PSScriptRoot '../..')).Path
}

function Get-VexoVersion {
    param([string]$Root = (Get-ProjectRoot))
    $text = Get-Content -LiteralPath (Join-Path $Root 'CMakeLists.txt') -Raw
    $major = [regex]::Match($text, 'set\(Vexo_VersionMajor\s+(\d+)\)').Groups[1].Value
    $minor = [regex]::Match($text, 'set\(Vexo_VersionMinor\s+(\d+)\)').Groups[1].Value
    $patch = [regex]::Match($text, 'set\(Vexo_VersionPatch\s+(\d+)\)').Groups[1].Value
    if (!$major -or !$minor -or !$patch) {
        throw 'Cannot read Vexo version from CMakeLists.txt'
    }
    return "$major.$minor.$patch"
}

function ConvertTo-VersionComma {
    param([string]$Version)
    if ($Version -notmatch '^\d+\.\d+\.\d+$') {
        throw "Version must have the form major.minor.patch: $Version"
    }
    $parts = @($Version.Split('.'))
    while ($parts.Count -lt 4) { $parts += '0' }
    return ($parts -join ',')
}

function Get-SevenZip {
    $command = Get-Command 7z.exe -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    foreach ($candidate in @(
        (Join-Path $env:ProgramFiles '7-Zip\7z.exe'),
        (Join-Path ${env:ProgramFiles(x86)} '7-Zip\7z.exe')
    )) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) {
            return (Resolve-Path -LiteralPath $candidate).Path
        }
    }
    throw 'Install 7-Zip or add 7z.exe to PATH'
}

function Remove-Tree {
    param([string]$Path)
    if (!$Path -or !(Test-Path -LiteralPath $Path)) { return }
    Get-ChildItem -LiteralPath $Path -Recurse -Force -ErrorAction SilentlyContinue | ForEach-Object {
        try { $_.Attributes = [IO.FileAttributes]::Normal } catch {}
    }
    Remove-Item -LiteralPath $Path -Recurse -Force -ErrorAction SilentlyContinue
    if (Test-Path -LiteralPath $Path) {
        throw "Could not remove $Path"
    }
}

function Get-VcVars64 {
    $vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
    if (Test-Path -LiteralPath $vswhere) {
        $installations = & $vswhere -latest -products * -prerelease `
            -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath 2>$null
        foreach ($installation in @($installations)) {
            if (!$installation) { continue }
            $vcvars = Join-Path $installation 'VC\Auxiliary\Build\vcvars64.bat'
            if (Test-Path -LiteralPath $vcvars) { return $vcvars }
        }
    }
    foreach ($base in @(
        (Join-Path $env:ProgramFiles 'Microsoft Visual Studio'),
        (Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio')
    )) {
        if (!(Test-Path -LiteralPath $base)) { continue }
        $found = Get-ChildItem -LiteralPath $base -Filter 'vcvars64.bat' -Recurse -File -ErrorAction SilentlyContinue |
            Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    throw 'Visual Studio C++ build tools (vcvars64.bat) were not found'
}

function Invoke-VcScript {
    param(
        [Parameter(Mandatory)][string]$VcVars,
        [Parameter(Mandatory)][string]$Script
    )
    $scriptPath = Join-Path ([IO.Path]::GetTempPath()) ('vexo-build-' + [guid]::NewGuid().ToString('N') + '.cmd')
    $content = "@echo off`r`nsetlocal`r`ncall `"$VcVars`" >nul`r`nif errorlevel 1 exit /b 1`r`n$Script`r`n"
    [IO.File]::WriteAllText($scriptPath, $content, [Text.Encoding]::ASCII)
    try {
        & cmd.exe /d /c "`"$scriptPath`"" | Out-Host
        $code = $LASTEXITCODE
    } finally {
        Remove-Item -LiteralPath $scriptPath -Force -ErrorAction SilentlyContinue
    }
    if ($code -ne 0) { throw "Visual Studio build command failed with exit code $code" }
}

function Get-StringHash {
    param([string]$Text)
    $sha = [Security.Cryptography.SHA256]::Create()
    try {
        $bytes = [Text.Encoding]::UTF8.GetBytes($Text)
        return ([BitConverter]::ToString($sha.ComputeHash($bytes))).Replace('-', '')
    } finally {
        $sha.Dispose()
    }
}
