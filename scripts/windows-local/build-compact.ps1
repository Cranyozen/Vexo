# Run in an x64 VS developer PowerShell with CMake and Ninja on PATH.
param(
    [Parameter(Mandatory)][string]$ThirdParty,
    [string]$Destination = "$PSScriptRoot/../../out/Vexo-Compact",
    [int]$Jobs = 10,
    [string]$AssimpSource,
    [switch]$BuildQt,
    [string]$StaticQt = "$PSScriptRoot/../../out/q6/sdk",
    [string]$OcctSource = "$PSScriptRoot/../../out/q6/OCCT-a016080bf6738d6aeae020badee4e888ad1540a5",
    [switch]$CompactTables = $true,
    [switch]$OcctLto,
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
function Build-StaticQt($version, $prefix) {
    $base = "out/q6/qtbase-everywhere-src-$version"
    $svg = "out/q6/qtsvg-everywhere-src-$version"
    foreach ($source in $base,$svg) {
        if (!(Select-String -LiteralPath "$source/.cmake.conf" -SimpleMatch -Quiet `
                -Pattern ('set(QT_REPO_MODULE_VERSION "' + $version + '")'))) {
            throw "Expected Qt $version sources in $source"
        }
    }
    $disabled = @(
        'network','sql','concurrent','xml','printsupport','opengl_dynamic','vulkan','icu',
        'freetype','dbus','pdf','wizard','calendarwidget','datetimeedit','dial','lcdnumber',
        'mdiarea','keysequenceedit','columnview','undoview','systemtrayicon','syntaxhighlighter',
        'datawidgetmapper'
    ) | ForEach-Object { "-DQT_FEATURE_$_=OFF" }
    $common = @('-G','Ninja','-DCMAKE_BUILD_TYPE=MinSizeRel',"-DCMAKE_INSTALL_PREFIX=$prefix",
                '-DQT_BUILD_TESTS=OFF','-DQT_BUILD_EXAMPLES=OFF')
    Invoke-CompactCMake -S $base -B out/q6/b @common -DBUILD_SHARED_LIBS=OFF -DQT_BUILD_BENCHMARKS=OFF `
        -DQT_FEATURE_optimize_size=ON -DQT_FEATURE_opengl_desktop=ON @disabled `
        '-DCMAKE_CXX_FLAGS_MINSIZEREL=/O1 /Gy /Gw /DNDEBUG' '-DCMAKE_C_FLAGS_MINSIZEREL=/O1 /Gy /Gw /DNDEBUG'
    Invoke-CompactCMake --build out/q6/b --target install --parallel $Jobs
    Invoke-CompactCMake -S $svg -B out/q6/s @common "-DCMAKE_PREFIX_PATH=$prefix"
    Invoke-CompactCMake --build out/q6/s --target install --parallel $Jobs
    Copy-Item "$base/LICENSES/LGPL-3.0-only.txt","$base/LICENSES/GPL-3.0-only.txt" -Destination $prefix
}
Push-Location "$PSScriptRoot/../.."
try {
    $occ = "$PWD/out/q6/occ"
    if ($OcctLto) { $occ = "$PWD/out/q6/occgl" }
    $app = "$PWD/out/q6/app"
    $occtSrc = (Get-Item -LiteralPath $OcctSource).FullName
    $occtSdk = (Get-Item -LiteralPath "$sdk/../opencascade-7.9.3").FullName
    $workflow = Get-Content .github/workflows/ci_windows.yml -Raw
    if ($workflow -notmatch "(?m)^ +version: '(\d+\.\d+\.\d+)'") { throw 'Missing CI Qt version' }
    $expected = $Matches[1]
    $qt = $ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($StaticQt)
    if ($BuildQt) { Build-StaticQt $expected $qt }
    if (!(Test-Path "$qt/lib/Qt6Core.lib") -or (Test-Path "$qt/bin/Qt6Core.dll")) {
        throw 'Expected a static Qt 6 SDK. Use -BuildQt to build it from source.'
    }
    if ((& "$qt/bin/qmake.exe" -query QT_VERSION) -ne $expected) { throw "Expected Qt $expected" }
    $assimp = "$PWD/deps/assimp-6.0.5"
    if ($AssimpSource) {
        $assimp = "$PWD/out/aisdk"
        # Include glTF primitive fallback and the OBJ reader used by ZPAC.
        $formats = '3DS','3MF','AMF','BLEND','COLLADA','FBX','GLTF','OBJ','X','X3D'
        $readers = foreach ($format in $formats) { "-DASSIMP_BUILD_${format}_IMPORTER=ON" }
        Invoke-CompactCMake -S $AssimpSource -B out/aismall -G Ninja -DCMAKE_BUILD_TYPE=Release `
            "-DCMAKE_INSTALL_PREFIX=$assimp" -DBUILD_SHARED_LIBS=OFF -DASSIMP_BUILD_TESTS=OFF `
            -DASSIMP_BUILD_ZLIB=ON -DASSIMP_NO_EXPORT=ON -DASSIMP_WARNINGS_AS_ERRORS=OFF `
            -DASSIMP_BUILD_ALL_IMPORTERS_BY_DEFAULT=OFF @readers `
            "-DCMAKE_CXX_FLAGS_RELEASE=/O1 /GL /Gy /Gw /DNDEBUG" "-DCMAKE_C_FLAGS_RELEASE=/O1 /GL /Gy /Gw /DNDEBUG"
        Invoke-CompactCMake --build out/aismall --target install --parallel $Jobs
    }
    Invoke-CompactCMake -S cmake/compact-occt -B $occ -G Ninja -DCMAKE_BUILD_TYPE=Release `
        "-DVexo_OCCTLTO:BOOL=$OcctLto" "-DVexo_CompactTables:BOOL=$CompactTables" `
        "-DOCCT_SOURCE:PATH=$occtSrc" "-DOCCT_INCLUDE:PATH=$occtSdk/inc" `
        "-DRUNTIME:PATH=$PWD/dist/runtime" "-DTHIRD_PARTY:PATH=$sdk"
    Invoke-CompactCMake --build $occ --parallel $Jobs
    if ($CompactTables) {
        Invoke-CompactCMake --build $occ --target check_tables --parallel $Jobs
        & "$occ/check_tables.exe"
        if ($LASTEXITCODE) { throw 'OCCT table verification failed' }
    }
    Invoke-CompactCMake -S . -B $app -G Ninja -DCMAKE_BUILD_TYPE=Release `
        -DCMAKE_TRY_COMPILE_CONFIGURATION=Release `
        "-DCMAKE_PREFIX_PATH=$qt;$assimp" "-DQT_DIR:PATH=$qt/lib/cmake/Qt6" "-DQt6_DIR:PATH=$qt/lib/cmake/Qt6" `
        "-Dassimp_DIR:PATH=$assimp/lib/cmake/assimp-6.0" `
        -DOpenCASCADE_FOUND=ON "-DOpenCASCADE_DIR=$occtSrc" `
        "-DOpenCASCADE_INCLUDE_DIR:PATH=$occtSdk/inc" `
        "-DVexo_CompactOCCT:FILEPATH=$occ/VexoOCCT.lib" "-DVexo_FreeTypeLibrary:FILEPATH=$($ft[0].FullName)" `
        -DVexo_PrivateRuntime=ON -DVexo_EnablePch=ON -DVexo_PostBuildCopyRuntimeDLLs=OFF `
        -DVexo_BuildPluginAssimp=ON "-DVexo_BuildConvCli:BOOL=$TestImages"
    if (!(Select-String -Quiet -Path "$app/CMakeCache.txt" -Pattern '^VEXO_ZIP_QT6_(Gui|Core):INTERNAL=1$')) {
        throw 'Static Qt must provide the ZIP API for Bambu 3MF and ZPAC'
    }
    $targets = @('vexo')
    if ($TestImages) { $targets += 'vexo-conv' }
    Invoke-CompactCMake --build $app --parallel $Jobs --target @targets
    & "$PSScriptRoot/package.ps1" -Source "$PWD/dist" -CompactExe "$app/vexo.exe" -Destination $Destination -StaticQt
    Copy-Item -LiteralPath "$app/vexo-preview.dll" -Destination $Destination -Force
    Copy-Item "$qt/LGPL-3.0-only.txt","$qt/GPL-3.0-only.txt" -Destination $Destination
    if ($AssimpSource) {
        if (Get-ChildItem -LiteralPath "$Destination/runtime" -Filter 'assimp*.dll') {
            throw 'Expected static Assimp'
        }
        Copy-Item -LiteralPath "$AssimpSource/LICENSE" -Destination "$Destination/ASSIMP-LICENSE.txt"
    }
    Copy-Item "$occtSrc/LICENSE_LGPL_21.txt","$occtSrc/OCCT_LGPL_EXCEPTION.txt" -Destination $Destination
    if ($TestImages) {
        & "$PSScriptRoot/test-compact-images.ps1" -Package $Destination -Converter "$app/vexo-conv.exe"
    }
    & "$PSScriptRoot/archive.ps1" -Package $Destination -CompactTables:$CompactTables
} finally { Pop-Location }
