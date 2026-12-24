# Fixtures from schwitters/swmodelreader, SwModelReader.Net/SwModelReaderUnitTest/models
param(
    [Parameter(Mandatory)][string]$Coffee,
    [Parameter(Mandatory)][string]$CoffeePot,
    [string]$Build = 'build-ui'
)
$ErrorActionPreference = 'Stop'
$dir = (Resolve-Path $Build).Path
$oldPath = $env:PATH
$oldPlugins = $env:QT_PLUGIN_PATH
try {
    $env:PATH = "$dir\runtime;$oldPath"
    $env:QT_PLUGIN_PATH = "$dir\runtime\QtPlugins"
    $out = New-Item -ItemType Directory -Path (Join-Path $dir ([guid]::NewGuid().ToString()))
    $expected = 1012,2164
    $models = $Coffee,$CoffeePot
    for ($i = 0; $i -lt 2; $i++) {
        $stl = Join-Path $out.FullName "$i.stl"
        & "$dir\vexo-conv.exe" $models[$i] -e $stl
        if ($LASTEXITCODE) { throw "Import failed for sample $i" }
        $bytes = [IO.File]::ReadAllBytes($stl)
        if ([BitConverter]::ToUInt32($bytes,80) -ne $expected[$i] -or
            $bytes.Length -ne (84 + 50*$expected[$i])) { throw "Unexpected mesh for sample $i" }
    }

    $bad = Join-Path $out.FullName 'truncated.sldprt'
    $data = [IO.File]::ReadAllBytes((Resolve-Path $Coffee).Path)
    [IO.File]::WriteAllBytes($bad, $data[0..127])
    & "$dir\vexo-conv.exe" $bad -e (Join-Path $out.FullName 'bad.stl')
    if ($LASTEXITCODE -ne 1) { throw 'Expected a clean rejection of truncated data' }
    Write-Output "SLDPRT checks passed. Outputs in $out"
}
finally {
    $env:PATH = $oldPath
    $env:QT_PLUGIN_PATH = $oldPlugins
}
