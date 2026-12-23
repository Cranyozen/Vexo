$root = (Resolve-Path "$PSScriptRoot/../..").Path
Set-Location $root
$ErrorActionPreference='Stop'
& "$PSScriptRoot/runtime.ps1"
$dst=Join-Path $root 'dist/vexo.exe'
try { Copy-Item -LiteralPath build-ui/vexo.exe -Destination $dst -Force }
catch {
    Get-Process -Name vexo -ErrorAction SilentlyContinue | Where-Object Path -eq $dst | ForEach-Object {
        Stop-Process -Id $_.Id -Force
        $_.WaitForExit(3000) | Out-Null
    }
    Copy-Item -LiteralPath build-ui/vexo.exe -Destination $dst -Force
}
if ((Get-FileHash $dst).Hash -ne (Get-FileHash build-ui/vexo.exe).Hash) { throw "Deployment failed" }
Copy-Item -LiteralPath LICENSE.txt -Destination dist/LICENSE -Force
