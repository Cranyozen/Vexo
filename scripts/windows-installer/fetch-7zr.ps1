[CmdletBinding()]
param(
    [string]$Output = '',
    [string]$CacheDir = '',
    [switch]$Force
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'common.ps1')

$root = Get-ProjectRoot
if (!$Output) { $Output = Join-Path $root 'out/tools/7zr.exe' }
if (!$CacheDir) { $CacheDir = Join-Path $root 'out/cache' }
$version = '26.06'
$url = "https://github.com/ip7z/7zip/releases/download/$version/7zr.exe"
$expected = 'E80DB2DAD715A6C5ADABE292D31ED54E11F4E9B99CA349827B50573B175891BC'

function Test-Expected([string]$Path) {
    return (Test-Path -LiteralPath $Path -PathType Leaf) -and
        ((Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash -eq $expected)
}

New-Item -ItemType Directory -Force -Path $CacheDir | Out-Null
New-Item -ItemType Directory -Force -Path (Split-Path -Parent $Output) | Out-Null
$cacheFile = Join-Path $CacheDir "7zr-$version.exe"
if ($Force -or !(Test-Expected $cacheFile)) {
    Write-Host "Downloading 7-Zip $version reduced extractor (7zr.exe)..."
    $partial = "$cacheFile.part"
    Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
    Invoke-WebRequest -Uri $url -OutFile $partial -UseBasicParsing
    if (!(Test-Expected $partial)) {
        $actual = if (Test-Path -LiteralPath $partial) {
            (Get-FileHash -LiteralPath $partial -Algorithm SHA256).Hash
        } else { '<missing>' }
        Remove-Item -LiteralPath $partial -Force -ErrorAction SilentlyContinue
        throw "Downloaded 7zr.exe has an unexpected hash: $actual"
    }
    Move-Item -LiteralPath $partial -Destination $cacheFile -Force
}
if ($Force -or !(Test-Expected $Output)) {
    Copy-Item -LiteralPath $cacheFile -Destination $Output -Force
}
$info = Get-Item -LiteralPath $Output
Write-Host "Using 7zr.exe $version ($($info.Length) bytes, $Output)"
return $Output
