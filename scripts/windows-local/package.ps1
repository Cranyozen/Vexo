# Run from an x64 VS developer shell. Never modify the input deployment.
param(
    [string]$Source = "$PSScriptRoot/../../build/deploy",
    [string]$Destination = "$PSScriptRoot/../../out/Vexo-Windows-x64-Release",
    [string]$Service,
    [string]$CompactExe,
    [switch]$StaticQt
)
$ErrorActionPreference = 'Stop'
$root = (Get-Item -LiteralPath $Source).FullName
$runtime = if (Test-Path "$root/runtime/runtime.manifest") { (Get-Item "$root/runtime").FullName } else { $root }
$replacements = @{}
if ($StaticQt -and !$CompactExe) { throw 'Static Qt requires a compact executable' }
if ($CompactExe) {
    if ($Service -or $runtime -eq $root) { throw 'Compact builds require a private runtime and no TKService override' }
    $replacements['vexo.exe'] = (Get-Item -LiteralPath $CompactExe).FullName
}
function Get-ServiceExports($Path) {
    $lines = & dumpbin /nologo /exports $Path
    if ($LASTEXITCODE) { throw "Cannot read exports of $Path" }
    foreach ($line in $lines) {
        if ($line -match '^\s+\d+\s+\w+\s+\w+\s+(\S+)') { $Matches[1] }
    }
}
if ($Service) {
    $original = Get-Item -LiteralPath "$runtime/TKService.dll"
    $Service = (Get-Item -LiteralPath $Service).FullName
    $expected = Get-ServiceExports $original.FullName
    $actual = Get-ServiceExports $Service
    if (!$expected -or !$actual -or (Compare-Object $expected $actual)) {
        throw 'TKService exports differ from the installed OCCT build'
    }
    $replacements['TKService.dll'] = $Service
}

# Keep all plugins and dynamic loaders as roots. Only omit reviewed candidates
# that no retained binary imports (dumpbin also reports delay imports).
$optional = @{}
$roots = @()
$files = Get-ChildItem -LiteralPath $root -File -Recurse
if ($StaticQt) {
    # The static build embeds its platform, style and SVG plugins.
    $files = $files | Where-Object {
        $_.FullName -notlike "$runtime\QtPlugins\*" -and
        !($_.DirectoryName -eq $runtime -and $_.Name -match '^Qt[56].*\.dll$')
    }
}
foreach ($file in $files) {
    $staticCandidate = $CompactExe -and $file.Name -match '^(TK.*|FreeImage|jemalloc|tbb.*|vcomp140|assimp-vc\d+-mt)\.dll$'
    if ($file.DirectoryName -eq $runtime -and ($staticCandidate -or $file.Name -match '^(av(codec|format|device|filter|util)-\d+|sw(scale|resample)-\d+|openvr_api|FreeImagePlus|tbbmalloc(_proxy)?|concrt140|msvcp140_(2|atomic_wait|codecvt_ids)|vccorlib140|vcruntime140_threads)\.dll$')) {
        $optional[$file.Name] = $file
    } elseif ($file.Extension -in '.exe','.dll') {
        $roots += if ($replacements[$file.Name]) { $replacements[$file.Name] } else { $file.FullName }
    }
}
while ($roots.Count) {
    $imports = & dumpbin /nologo /dependents @roots
    if ($LASTEXITCODE) { throw 'Cannot inspect runtime dependencies' }
    $roots = @()
    foreach ($line in $imports) {
        $name = $line.Trim()
        if ($StaticQt -and $name -match '^Qt\d.*\.dll$') { throw "Unexpected dynamic Qt import: $name" }
        if ($CompactExe -and $name -match '^TK.*\.dll$') { throw "Expected static OCCT, found import $name" }
        if ($CompactExe -and $name -match '^tbb.*\.dll$') { throw "Unexpected TBB dependency: $name" }
        if ($optional.ContainsKey($name)) {
            $roots += $optional[$name].FullName
            $optional.Remove($name)
        }
    }
}
$outDir = (New-Item -ItemType Directory -Path $Destination).FullName
foreach ($file in $files) {
    if ($optional[$file.Name] -eq $file -or $file.Extension -eq '.pxx') { continue }
    # OCCT 7.9 embeds the shaders and English message catalogs in the executable.
    if ($CompactExe -and $file.FullName -match '\\OpenCascade\\((Shaders|SHMessage|XSMessage)\\|.*\\FILES$)') { continue }
    # Vexo uses model textures and its own clipping image. OCCT checks for
    # MatraDatavision when resolving the preset directory.
    if ($file.DirectoryName -eq (Join-Path $runtime 'OpenCascade\Textures') -and
        $file.Extension -in '.rgb','.rgba' -and $file.Name -ne '2d_MatraDatavision.rgb') { continue }
    $target = Join-Path $outDir $file.FullName.Substring($root.Length + 1)
    [IO.Directory]::CreateDirectory([IO.Path]::GetDirectoryName($target)) | Out-Null
    $inputPath = if ($replacements[$file.Name]) { $replacements[$file.Name] } else { $file.FullName }
    Copy-Item -LiteralPath $inputPath -Destination $target
}
if ($runtime -ne $root) { & "$PSScriptRoot/runtime.ps1" -Runtime "$outDir/runtime" }
$bytes = (Get-ChildItem $outDir -Recurse -File | Measure-Object Length -Sum).Sum
Write-Host "Package $bytes bytes. Omitted DLLs: $($optional.Keys -join ', ')"
