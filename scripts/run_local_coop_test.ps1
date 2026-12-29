[CmdletBinding()]
param(
    [ValidateSet('all','player_settings','adventure_mouse_pad','coop_imitater_mouse_pad','coop_imitater_pad_mouse','coop_imitater_mouse_first')]
    [string]$Scenario = 'all'
)

$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$root = Join-Path (Get-Location) ('runtime-data/local-coop/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID")
New-Item -ItemType Directory -Path $root -Force | Out-Null
foreach ($name in 'local_player_settings','adventure_pad_mouse','adventure_mouse_pad','coop_imitater_mouse_pad','coop_imitater_pad_mouse','coop_imitater_mouse_first') {
    # Verify a real restart with the saved layout. Only these two runs share a profile.
    $case = if ($name -in 'local_player_settings','adventure_pad_mouse') { 'player_settings' } else { $name }
    if ($Scenario -ne 'all' -and $case -ne $Scenario) { continue }
    $user = Join-Path $root $case
    $options = @('--pvz_mouse_cursor=true','--pvz_input_trace=true','--pvz_test_unlock=true',
        '--pvz_replay_controller=true','--pvz_cursor_mode=pc','--pvz_pause_on_focus_loss=false',
        '--pvz_deterministic_seed=42','--pvz_deterministic_clock=1792195200')
    if ($case -in 'adventure_mouse_pad','player_settings') {
        $options += '--pvz_replay_pad_count=1'
        $replay = "$name.csv"
        $seconds = if ($name -eq 'local_player_settings') { 18 } else { 32 }
    } else {
        Copy-Item -LiteralPath runtime-data/zen-shop-probe-user -Destination $user -Recurse
        $options += @('--pvz_replay_frame_locked=true','--pvz_vsync=false',
            '--pvz_frame_limit=180','--pvz_fps_cap_60=false')
        $replay = "$name.steps.csv"
        $seconds = 90
    }
    $options += "--pvz_input_replay=$((Resolve-Path "tests/replays/$replay").Path.Replace('\','/'))"
    $run = & ./smoke.ps1 -ReplayWindow -Seconds $seconds -UserDataRoot $user -GameArgs $options | ConvertFrom-Json
    if (!$run.survived -or !$run.gpu_initialized -or $run.fatal.Count -or !$run.replay_window.complete) {
        throw "Failed replay $name. See $($run.log_files)"
    }
    python -I scripts/check_local_coop.py $name @($run.log_files)
    if ($LASTEXITCODE) { throw "Failed checks for $name. See $($run.log_files)" }
}
