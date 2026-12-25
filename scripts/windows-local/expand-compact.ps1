# Copy verified files into a fresh directory. Leave the old installation intact.
param(
    [Parameter(Mandatory)][string]$Base,
    [string]$Destination = "$PSScriptRoot/../Vexo-Compact"
)
$ErrorActionPreference = 'Stop'
$old = (Get-Item -LiteralPath $Base).FullName
$entries = Get-Content -Raw -LiteralPath "$PSScriptRoot/files.json" | ConvertFrom-Json
foreach ($entry in $entries) {
    if ($entry.path -notmatch '^[\w.-]+(\\[\w.-]+)*$' -or $entry.path.Split('\') -contains '..') {
        throw 'Invalid update path'
    }
    $source = if ($entry.reuse) { $old } else { $PSScriptRoot }
    $file = Join-Path $source $entry.path
    if (!(Test-Path -LiteralPath $file -PathType Leaf) -or
        (Get-FileHash -LiteralPath $file).Hash -ne $entry.hash) {
        throw "Missing or different file: $file. Use the full compact package."
    }
}
$outDir = (New-Item -ItemType Directory -Path $Destination).FullName
foreach ($entry in $entries) {
    $source = if ($entry.reuse) { $old } else { $PSScriptRoot }
    $target = Join-Path $outDir $entry.path
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target)) | Out-Null
    Copy-Item -LiteralPath (Join-Path $source $entry.path) -Destination $target
}
Write-Host "Ready: $outDir/vexo.exe"
