# Requires PowerShell 7, Git and a Windows build of Vexo.
param([string]$Exe = 'build/Release/vexo.exe')
$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot/../.."
try {
    Add-Type -AssemblyName System.Drawing
    $exePath = (Resolve-Path $Exe).Path
    $dir = (New-Item -ItemType Directory -Force checks/formats).FullName
    $models = @(
        'cube.step','cube.iges','cube.brep','lwpolyline_closed_duplicate_last_vertex.dxf',
        'face_trsf_scale_almost_1.stl','cube.obj','cube.ply','cube.off','cube.gltf','cube.wrl'
    ) | ForEach-Object { (Resolve-Path "tests/inputs/$_").Path }
    # Assimp v6.0.2 test fixtures and their Git blob IDs
    $samples = [ordered]@{
        'BLEND/BlenderDefault_248.blend' = 'f7aa9c7689371e0c35310b2cfcfb1789dbbcbcfd'
        'X/test_cube_text.x' = '9fd16e42b9f8587897368b9285b9bddb3690c0d0'
        'AMF/test1.amf' = '830b50804bc2ec8f136fe2766c2d8257f886cde1'
        '3DS/RotatingCube.3DS' = 'be08fbb994de5e3521b9a5f5d5c7735873b9de85'
        '3MF/box.3mf' = '3b5a8350d40fb2c878e274dddee47ec00e2201da'
        'Collada/cube_tristrips.dae' = '83909045a43ef29286c3934ef0c521d67d00d52d'
        'FBX/box.fbx' = 'cd60d72dad3222dcc9cdc7278fc0387297d4b4df'
        'X3D/HelloWorld.x3d' = '030e2f36c6833f4d276db52790d28ef213fca851'
        'glTF2/BoxTextured-glTF-Binary/BoxTextured.glb' = '03cd2acf941a0838722aa3e7243d33a8f459c22e'
    }
    foreach ($name in $samples.Keys) {
        $file = Join-Path $dir (Split-Path $name -Leaf)
        if (!(Test-Path -LiteralPath $file)) {
            Invoke-WebRequest "https://raw.githubusercontent.com/assimp/assimp/v6.0.2/test/models/$name" -OutFile $file
        }
        if ((git hash-object --no-filters -- $file) -ne $samples[$name]) { throw "Invalid fixture: $file" }
        $models += $file
    }
    $ini = Join-Path $dir 'preview.ini'
    Set-Content $ini -Encoding ascii @'
[export]
Image\width=912
Image\height=576
Image\backgroundColorStart=#020304
Image\backgroundColorEnd=#020304
Image\GraphicsShapeObjectDriver_displayMode=ShadedWithFaceBoundary
Image\GraphicsMeshObjectDriver_displayMode=Shaded
'@
    $failed = @()
    foreach ($model in $models) {
        $name = Split-Path $model -Leaf
        $png = Join-Path $dir "$name.png"
        if (Test-Path -LiteralPath $png) { Remove-Item -LiteralPath $png }
        $proc = Start-Process $exePath -WindowStyle Hidden -PassThru -ArgumentList "--thumbnail `"$ini`" `"$model`" `"$png`""
        if (!$proc.WaitForExit(90000)) { $proc.Kill(); throw "Timeout: $name" }
        $ok = $false
        if ($proc.ExitCode -eq 0 -and (Test-Path -LiteralPath $png)) {
            $img = [Drawing.Bitmap]::new($png)
            try {
                $bg = $img.GetPixel(0,0).ToArgb()
                $count = 0
                $lit = 0
                for ($y=0; $y -lt $img.Height; $y+=3) {
                    for ($x=0; $x -lt $img.Width; $x+=3) {
                        $pixel = $img.GetPixel($x,$y)
                        if ($pixel.ToArgb() -ne $bg) { $count++ }
                        if ($pixel.R -gt 51 -or $pixel.G -gt 51 -or $pixel.B -gt 51) { $lit++ }
                    }
                }
                $ok = $img.Width -eq 912 -and $img.Height -eq 576 -and $count -ge 8 -and $lit -ge 8
            } finally { $img.Dispose() }
        }
        if (!$ok) { $failed += $name }
        Write-Output "$name ok=$ok exit=$($proc.ExitCode)"
    }
    if ($failed.Count) { throw "Failed: $($failed -join ', ')" }
} finally { Pop-Location }
