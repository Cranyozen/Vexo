# Run from a Windows build tree with the local OCCT SDK.
param([string]$Header = 'src/graphics/pickable_shape.h', [int]$Size = 400)
$ErrorActionPreference = 'Stop'
Push-Location "$PSScriptRoot/../.."
try {
    New-Item -Force -ItemType Directory checks | Out-Null
    # Compile the actual feature builder without the viewer or selection backend.
    $source = Get-Content -Raw $Header
    $body = $source.Substring($source.IndexOf('    Handle(Poly_Triangulation) source;'))
    $body = $body.Substring(0, $body.LastIndexOf('};'))
    Set-Content checks/features.inc $body
    @'
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cl /nologo /EHsc /O2 /MD /std:c++17 /Ideps\inc /Ichecks scripts\windows-local\bench-mesh.cpp /Fochecks\mesh.obj /Fechecks\mesh.exe /link /libpath:deps\lib TKernel.lib TKMath.lib TKG3d.lib
'@ | Set-Content checks/mesh.cmd -Encoding ascii
    & ./checks/mesh.cmd
    if ($LASTEXITCODE) { throw 'Benchmark compilation failed' }
    $oldPath = $env:Path
    try {
        $env:Path = "$PWD/dist/runtime;$oldPath"
        & ./checks/mesh.exe
        if ($LASTEXITCODE) { throw 'Sampled distance mismatch' }
        foreach ($kind in 0,1,2,3) {
            & ./checks/mesh.exe $Size $kind
            if ($LASTEXITCODE) { throw 'Benchmark failed' }
        }
    } finally { $env:Path = $oldPath }
} finally { Pop-Location }
