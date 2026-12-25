# Run in an x64 VS developer PowerShell with CMake and Ninja on PATH.
param(
    [Parameter(Mandatory)][string]$ThirdParty,
    [string]$Destination = "$PSScriptRoot/../../out/Vexo-Compact",
    [int]$Jobs = 10,
    [switch]$TestImages
)
$ErrorActionPreference = 'Stop'
$sdk = (Get-Item -LiteralPath $ThirdParty).FullName
$ft = @(Get-Item "$sdk/freetype-*/lib/freetype.lib")
if ($ft.Count -ne 1) { throw 'Expected one FreeType SDK' }
function Invoke-CompactCMake {
    & cmake @args
    if ($LASTEXITCODE) { throw "CMake failed ($LASTEXITCODE)" }
}
Push-Location "$PSScriptRoot/../.."
try {
    $occ = "$PWD/out/compactocc"
    $app = "$PWD/build-mini"
    Invoke-CompactCMake -S cmake/compact-occt -B $occ -G Ninja -DCMAKE_BUILD_TYPE=Release `
        "-DOCCT_SOURCE:PATH=$PWD/deps/occt" "-DOCCT_INCLUDE:PATH=$PWD/deps/inc" `
        "-DRUNTIME:PATH=$PWD/dist/runtime" "-DTHIRD_PARTY:PATH=$sdk"
    Invoke-CompactCMake --build $occ --parallel $Jobs
    Invoke-CompactCMake -S . -B $app -G Ninja -DCMAKE_BUILD_TYPE=Release `
        "-DCMAKE_PREFIX_PATH=$PWD/deps/5.15.2/msvc2019_64;$PWD/deps/assimp-6.0.5" `
        -DOpenCASCADE_FOUND=ON "-DOpenCASCADE_DIR=$PWD/deps/occt" `
        "-DOpenCASCADE_INCLUDE_DIR:PATH=$PWD/deps/inc" `
        "-DVexo_CompactOCCT:FILEPATH=$occ/VexoOCCT.lib" "-DVexo_FreeTypeLibrary:FILEPATH=$($ft[0].FullName)" `
        -DVexo_PrivateRuntime=ON -DVexo_EnablePch=ON -DVexo_PostBuildCopyRuntimeDLLs=OFF `
        -DVexo_BuildPluginAssimp=ON "-DVexo_BuildConvCli:BOOL=$TestImages"
    $targets = @('vexo')
    if ($TestImages) { $targets += 'vexo-conv' }
    Invoke-CompactCMake --build $app --parallel $Jobs --target @targets
    & "$PSScriptRoot/package.ps1" -CompactExe "$app/vexo.exe" -Destination $Destination
    Copy-Item deps/occt/LICENSE_LGPL_21.txt,deps/occt/OCCT_LGPL_EXCEPTION.txt -Destination $Destination
    if ($TestImages) {
        & "$PSScriptRoot/test-compact-images.ps1" -Package $Destination -Converter "$app/vexo-conv.exe"
    }
    & "$PSScriptRoot/archive.ps1" -Package $Destination
} finally { Pop-Location }
