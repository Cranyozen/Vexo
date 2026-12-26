# Requires an extracted compact package and a converter built with the same OCCT.
param(
    [Parameter(Mandatory)][string]$Package,
    [string]$Converter = "$PSScriptRoot/../../build-mini/vexo-conv.exe"
)
$ErrorActionPreference = 'Stop'
Add-Type -AssemblyName System.Drawing
$packageDir = (Get-Item -LiteralPath $Package).FullName
$exe = (Get-Item -LiteralPath $Converter).FullName
$dir = (New-Item -Type Directory "$PSScriptRoot/../../checks/images-$([guid]::NewGuid())").FullName
$oldPath = $env:PATH
$oldPlugins = $env:QT_PLUGIN_PATH

function Invoke-ImageTest($Program, $Arguments) {
    $p = Start-Process $Program -ArgumentList $Arguments -WorkingDirectory $dir -WindowStyle Hidden -PassThru
    if (!$p.WaitForExit(30000)) { $p.Kill(); throw "Timed out: $Arguments" }
    if ($p.ExitCode) { throw "Failed: $Arguments ($($p.ExitCode))" }
}

try {
    $env:PATH = "$packageDir/runtime;$env:SystemRoot\System32;$env:SystemRoot"
    $env:QT_PLUGIN_PATH = "$packageDir/runtime/QtPlugins"
    @'
[export]
Image\width=320
Image\height=240
'@ | Set-Content "$dir/render.ini" -Encoding ascii
    @'
mtllib colors.mtl
o Quad
v 0 0 0
v 10 0 0
v 10 10 0
v 0 10 0
vt 0 0
vt 1 0
vt 1 1
vt 0 1
usemtl check
f 1/1 2/2 3/3
f 1/1 3/3 4/4
'@ | Set-Content "$dir/quad.obj" -Encoding ascii
    "newmtl check`nKd 1 1 1`nmap_Kd colors.tga" | Set-Content "$dir/colors.mtl" -Encoding ascii

    # Two equivalent 2x2 textures. Raw BGR starts top-left, RLE BGRA bottom-right.
    [byte[]]$raw = 0,0,2,0,0,0,0,0,0,0,0,0,2,0,2,0,24,32, 0,0,255,0,0,255,0,255,0,255,0,0
    [byte[]]$rle = 0,0,10,0,0,0,0,0,0,0,0,0,2,0,2,0,32,24, 1,255,0,0,255,0,255,0,255,129,0,0,255,255
    foreach ($kind in 'raw','rle') {
        $data = if ($kind -eq 'raw') { $raw } else { $rle }
        [IO.File]::WriteAllBytes("$dir/colors.tga", $data)
        Invoke-ImageTest "$packageDir/vexo.exe" "--thumbnail render.ini quad.obj $kind.png"
    }
    Copy-Item "$PSScriptRoot/../../tests/inputs/cube.step" $dir
    Invoke-ImageTest $exe '--no-progress -u render.ini cube.step -e cube.gif -e cube.png'
    foreach ($pair in @(@('raw.png','rle.png'), @('cube.png','cube.gif'))) {
        $a = [Drawing.Bitmap]::new("$dir/$($pair[0])")
        $b = [Drawing.Bitmap]::new("$dir/$($pair[1])")
        try {
            if ($a.Width -ne 320 -or $a.Height -ne 240 -or $a.Size -ne $b.Size) { throw 'Unexpected image size' }
            $colored = $different = 0
            $colors = [Collections.Generic.HashSet[int]]::new()
            for ($y = 0; $y -lt $a.Height; $y += 4) {
                for ($x = 0; $x -lt $a.Width; $x += 4) {
                    $p = $a.GetPixel($x,$y)
                    $q = $b.GetPixel($x,$y)
                    [void]$colors.Add($q.ToArgb())
                    if ([Math]::Abs($p.R - $p.G) -gt 60) { $colored++ }
                    if ([Math]::Abs($p.R-$q.R)+[Math]::Abs($p.G-$q.G)+[Math]::Abs($p.B-$q.B) -gt 45) { $different++ }
                }
            }
            if ($pair[0] -eq 'raw.png' -and $colored -lt 100) { throw 'TGA texture missing' }
            if ($colors.Count -lt 3 -or $different -gt 48) { throw "Pixel mismatch: $pair ($different)" }
            Write-Host "$pair passed ($different differing samples)"
        } finally { $a.Dispose(); $b.Dispose() }
    }
} finally {
    $env:PATH = $oldPath
    $env:QT_PLUGIN_PATH = $oldPlugins
}
