# Requires a dedicated build with -DVexo_Benchmark=ON.
param(
    [Parameter(Mandatory)][string]$Model,
    [string]$Exe = 'dist/bench.exe',
    [switch]$FastStep,
    [int]$TimeoutSeconds = 1500
)
$ErrorActionPreference = 'Stop'
$modelPath = (Resolve-Path -LiteralPath $Model).Path
$exePath = (Resolve-Path -LiteralPath $Exe).Path
$dir = New-Item -ItemType Directory -Force "$PSScriptRoot/../../checks"
$log = Join-Path $dir.FullName ("step-" + [guid]::NewGuid() + ".txt")
$old = $env:VEXO_BENCH_LOG
try {
    $env:VEXO_BENCH_LOG = $log
    $arg = '"' + $modelPath + '"'
    if ($FastStep) { $arg = '--fast-step ' + $arg }
    $p = Start-Process -FilePath $exePath -WindowStyle Hidden -ArgumentList $arg -PassThru
    $timer = [Diagnostics.Stopwatch]::StartNew()
    while (!$p.WaitForExit(2000)) {
        $mem = Get-CimInstance Win32_OperatingSystem
        if ($mem.FreeVirtualMemory -lt 1800000 -or $timer.Elapsed.TotalSeconds -gt $TimeoutSeconds) {
            if (!$p.HasExited) { $p.Kill() }
            throw "Resource or time limit reached. Log $log"
        }
    }
    if ($p.ExitCode -ne 0) { throw "Benchmark failed ($($p.ExitCode))" }
    $result = Get-Content -LiteralPath $log
    $frames = @($result | Where-Object { $_ -match '^\d+(\.\d+)?$' } | ForEach-Object {
        [double]::Parse($_, [Globalization.CultureInfo]::InvariantCulture)
    })
    if ($frames.Count -ne 33) { throw "Missing frame timings in $log" }
    $result | Where-Object { $_ -match '[a-z]' }
    $ms = ($frames[3..32] | Measure-Object -Sum).Sum
    "Rotation FPS {0:N2}   Log {1}" -f (30000/$ms), $log
} finally {
    $env:VEXO_BENCH_LOG = $old
}
