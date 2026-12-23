param([switch]$Clean, [switch]$BuildOnly)
& "$PSScriptRoot/scripts/windows-local/build.ps1" @PSBoundParameters
