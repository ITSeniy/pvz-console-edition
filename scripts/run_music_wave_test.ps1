[CmdletBinding()]
param(
    [ValidateSet('night','laststand','all')][string]$Scenario = 'all',
    [string]$Baseline = 'runtime-data/zen-shop-probe-user'
)

$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
if ($env:PVZ_NATIVE_AUDIO -like '1*') {
    throw 'Unset PVZ_NATIVE_AUDIO for this comparison. It forces native audio even on the FMOD run.'
}
python -I -c "from numpy.lib.stride_tricks import sliding_window_view"
if ($LASTEXITCODE) { throw 'The replay comparison needs NumPy with sliding_window_view.' }
$root = Join-Path (Get-Location) ('runtime-data/music-wave/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID")
New-Item -ItemType Directory -Path $root -Force | Out-Null
Write-Host "Music comparison in $root"

foreach ($case in 'night','laststand') {
    if ($Scenario -ne 'all' -and $case -ne $Scenario) { continue }
    $replay = Join-Path $root "$case.csv"
    $checkArgs = @()
    if ($case -eq 'night') {
        Copy-Item -LiteralPath tests/replays/audio_wave_night.csv -Destination $replay
        $seconds = 108
    } else {
        Copy-Item -LiteralPath tests/replays/feedback_laststand_pc.csv -Destination $replay
        Add-Content -LiteralPath $replay -Encoding ascii -Value "`n85,415,315,move"
        $checkArgs += '--last-stand'
        $seconds = 96
    }

    foreach ($backend in 'fmod','native') {
        $user = Join-Path $root "$case-$backend-user"
        if ($case -eq 'laststand') {
            Copy-Item -LiteralPath $Baseline -Destination $user -Recurse
        }
        $native = ($backend -eq 'native').ToString().ToLowerInvariant()
        $options = @("--pvz_native_audio=$native",'--pvz_audio_trace=true','--pvz_audio_audit=true',
            '--pvz_test_music_wave=true','--pvz_input_trace=true','--pvz_test_unlock=true',
            '--pvz_mouse_cursor=true','--pvz_cursor_mode=pc','--pvz_replay_controller=true',
            '--pvz_pause_on_focus_loss=false','--pvz_replay_pad_count=1','--pvz_deterministic_seed=42',
            '--pvz_deterministic_clock=1792195200',"--pvz_input_replay=$($replay.Replace('\','/'))",
            "--pvz_audio_seam_trace=$root/$case-$backend.jsonl")
        $run = & ./smoke.ps1 -ReplayWindow -Seconds $seconds -UserDataRoot $user -GameArgs $options | ConvertFrom-Json
        if (!$run.survived -or !$run.gpu_initialized -or $run.fatal.Count -or !$run.replay_window.complete) {
            throw "Failed $case ($backend). See $($run.log_files)"
        }
        Copy-Item -LiteralPath $run.log_files[0] -Destination "$root/$case-$backend.log"
    }
    python -I scripts/check_music_wave.py "$root/$case-fmod.log" "$root/$case-native.log" @checkArgs
    if ($LASTEXITCODE) { throw "Music mismatch in $case. See $root" }
}
