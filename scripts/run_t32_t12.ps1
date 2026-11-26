<#
T32: full T12 matrix (shop, services, multiplayer, feedback; -Deterministic) in one mode.
  -Mode base   : no native flags (env variables removed)
  -Mode native : REX_PVZ_NATIVE_RENDER=true, REX_PVZ_NATIVE_AUDIO=true, REX_PVZ_NATIVE_IO=true
Copies the *-runs.json / *-validation.json reports to runtime-data/t32/t12-<mode>/.
#>
param([ValidateSet('base', 'native')][string]$Mode = 'base')
$ErrorActionPreference = 'Continue'
Set-Location (Split-Path $PSScriptRoot -Parent)
foreach ($n in 'REX_PVZ_NATIVE_RENDER', 'REX_PVZ_NATIVE_AUDIO', 'REX_PVZ_NATIVE_IO', 'PVZ_NATIVE_AUDIO') { Remove-Item "Env:$n" -ErrorAction SilentlyContinue }
if ($Mode -eq 'native') {
    $env:REX_PVZ_NATIVE_RENDER = 'true'; $env:REX_PVZ_NATIVE_AUDIO = 'true'; $env:REX_PVZ_NATIVE_IO = 'true'
}
$dest = "runtime-data/t32/t12-$Mode"
New-Item -ItemType Directory -Force $dest | Out-Null
foreach ($s in 'shop', 'services', 'multiplayer', 'feedback') {
    $sw = [Diagnostics.Stopwatch]::StartNew()
    & powershell -NoProfile -ExecutionPolicy Bypass -File "scripts/run_${s}_regression.ps1" -Deterministic *> "$dest/$s-run.txt"
    $runExit = $LASTEXITCODE
    python scripts/check_${s}_regression.py *> "$dest/$s-check.txt"
    $chkExit = $LASTEXITCODE
    Get-ChildItem runtime-data -Filter "$s-*-runs.json", "$s-*-validation.json" -ErrorAction SilentlyContinue | Copy-Item -Destination $dest
    Get-ChildItem runtime-data -Filter "*$s*-runs.json" | Copy-Item -Destination $dest -ErrorAction SilentlyContinue
    Get-ChildItem runtime-data -Filter "*$s*-validation.json" | Copy-Item -Destination $dest -ErrorAction SilentlyContinue
    "{0} mode={1} run_exit={2} check_exit={3} seconds={4:N0}" -f $s, $Mode, $runExit, $chkExit, $sw.Elapsed.TotalSeconds | Tee-Object -FilePath "$dest/summary.txt" -Append
}
