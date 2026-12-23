param([switch]$Clean, [switch]$BuildOnly)
$ErrorActionPreference = "Stop"
Push-Location "$PSScriptRoot/../.."
try {
    foreach ($path in "CMakeLists.txt","deps/inc","deps/lib","dist/runtime/QtPlugins","dist/runtime/OpenCascade") {
        if (!(Test-Path -LiteralPath $path)) { throw "Missing prerequisite: $path" }
    }
    $flags = if ($Clean) { "--clean-first" } else { "" }
    & "$PSScriptRoot/build-ui.cmd" $flags
    if ($LASTEXITCODE) { throw "Build failed. See build-ui/configure.log and build-ui/compile.log" }
    if (!$BuildOnly) { & "$PSScriptRoot/deploy.ps1" }
}
finally { Pop-Location }
