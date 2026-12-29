[CmdletBinding()]
param([string]$Baseline = 'runtime-data/zen-shop-probe-user',
      [ValidateSet('60','100','vsync','vsync60')][string[]]$Modes = @('60','100'),
      [ValidateSet('windowed','borderless')][string]$DisplayMode)

$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$root = Join-Path (Get-Location) ('runtime-data/input-timing/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID")
New-Item -ItemType Directory -Path $root -Force | Out-Null
# Use the normal wall clock and a seconds replay. Frame lock would make the
# last two delivery steps a property of the replay instead of a measurement.
foreach ($mode in $Modes) {
    $user = Join-Path $root "user-$mode"
    $dump = Join-Path $root "state-$mode.jsonl"
    $fps = if ($mode -eq '60') { 60 } else { 100 }
    $sync = ($mode -like 'vsync*').ToString().ToLowerInvariant()
    $cap = ($mode -eq 'vsync60').ToString().ToLowerInvariant()
    Copy-Item -LiteralPath $Baseline -Destination $user -Recurse
    $options = @('--pvz_mouse_cursor=true','--pvz_cursor_mode=pc','--pvz_test_unlock=true',
        '--pvz_pause_on_focus_loss=false','--pvz_input_trace=true','--pvz_deterministic_seed=42',
        '--pvz_replay_record_steps=true','--pvz_replay_frame_locked=false',"--pvz_vsync=$sync",
        "--pvz_fps_cap_60=$cap","--pvz_present_trace=$sync","--pvz_frame_limit=$fps","--pvz_state_dump=$dump",
        '--pvz_input_replay=tests/replays/izombie_burst.csv')
    if ($DisplayMode) { $options += "--pvz_display_mode=$DisplayMode" }
    $run = & ./smoke.ps1 -ReplayWindow -Seconds 50 -UserDataRoot $user -GameArgs $options | ConvertFrom-Json
    if (!$run.survived -or !$run.gpu_initialized -or $run.fatal.Count -or !$run.replay_window.complete) {
        throw "Failed replay in mode $mode. See $($run.log_files)"
    }
    python -I scripts/check_izombie_timing.py $run.log_files[0] $dump $mode
    if ($LASTEXITCODE) { throw "Failed timing check. See $($run.log_files) and $dump" }
}
