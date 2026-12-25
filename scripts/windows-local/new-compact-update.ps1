# Build an offline update against a specific extracted Windows release.
param(
    [Parameter(Mandatory)][string]$Base,
    [string]$Package = "$PSScriptRoot/../../out/Vexo-Compact",
    [string]$Destination = "$PSScriptRoot/../../out/Vexo-Compact-Update"
)
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $Package).FullName
$stage = (New-Item -ItemType Directory -Path $Destination).FullName
$entries = foreach ($file in Get-ChildItem -LiteralPath $root -Recurse -File) {
    $path = $file.FullName.Substring($root.Length + 1)
    $previous = Join-Path $Base $path
    $hash = (Get-FileHash -LiteralPath $file.FullName).Hash
    $reuse = $path -ne 'vexo.exe' -and (Test-Path -LiteralPath $previous -PathType Leaf) -and
        (Get-FileHash -LiteralPath $previous).Hash -eq $hash
    if (!$reuse) {
        $target = Join-Path $stage $path
        [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target)) | Out-Null
        Copy-Item -LiteralPath $file.FullName -Destination $target
    }
    [pscustomobject]@{ path = $path; hash = $hash; reuse = $reuse }
}
$entries | ConvertTo-Json | Set-Content "$stage/files.json" -Encoding utf8
Copy-Item "$PSScriptRoot/expand-compact.ps1" -Destination $stage
& "$PSScriptRoot/archive.ps1" -Package $stage
