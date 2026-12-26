param(
    [string]$Package = "$PSScriptRoot/../../out/Vexo-Windows-x64-Release",
    [switch]$CompactTables
)
$ErrorActionPreference = 'Stop'
$folder = (Get-Item -LiteralPath $Package).FullName.TrimEnd('\')
if (!(Test-Path -LiteralPath "$folder/vexo.exe" -PathType Leaf)) { throw "Missing vexo.exe in $folder" }
$archive = "$folder.7z"
# 7z 'a' updates existing archives and can leave obsolete DLLs behind.
if (Test-Path -LiteralPath $archive) { throw "Archive already exists: $archive" }
$sevenZip = (Get-Command 7z.exe -ErrorAction SilentlyContinue).Source
if (!$sevenZip) { $sevenZip = "$env:ProgramFiles/7-Zip/7z.exe" }
if (!(Test-Path -LiteralPath $sevenZip)) { throw 'Install 7-Zip or add 7z.exe to PATH' }

Push-Location -LiteralPath $folder
try {
    # BCJ2 separates x86 call and jump addresses. Share a dictionary across
    # DLLs and encode the two address streams as aligned 32-bit values.
    # Separate even and odd literal positions for the compact OCCT build.
    $main = '-m1=LZMA:d=96m:fb=273:mc=1000'
    if ($CompactTables) { $main += ':lp=1' }
    & $sevenZip a -t7z -mx9 -ms=on -m0=BCJ2 $main `
        -m2=LZMA:d=8m:fb=273:lc=0:lp=2 -m3=LZMA:d=8m:fb=273:lc=0:lp=2 `
        -mb0:1 -mb0s1:2 -mb0s2:3 $archive '*'
    if ($LASTEXITCODE) { throw '7-Zip compression failed' }
    & $sevenZip t $archive
    if ($LASTEXITCODE) { throw '7-Zip integrity check failed' }
} finally { Pop-Location }

$bytes = (Get-Item -LiteralPath $archive).Length
Write-Host "$archive ($bytes bytes)"
if ($bytes -gt 25000000) { Write-Warning 'Windows archive exceeds the 25 MB target' }
