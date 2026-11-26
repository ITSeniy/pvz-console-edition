<#
T32: aggregate benchmark of the native stack.
Inputs : build/pvz-console-edition.exe, tests/replays/native-proof/menu.csv (frame-locked, 5150 steps),
         a baseline profile (default runtime-data/zen-shop-probe-user).
Output : <OutputRoot>/benchmark.json and <OutputRoot>/<mode>-<n>/game.log.
Method : for each mode (base = Xenos + FMOD + XDK I/O, native = Render + Audio + I/O) run the replay
         $Runs times with --pvz_vsync=false and fixed seed/clock. Wall time is process start until the log
         line "PvZ frame replay completed"; ms/step = wall / 5150 (the T26 definition);
         cold_start_seconds = process start until "PvZ replay wait_title ready"; CPU = TotalProcessorTime
         of the game process at completion. Nothing is tuned: the process is killed at completion.
#>
[CmdletBinding()]
param([int]$Runs = 3, [string]$OutputRoot = 'runtime-data/t32/bench', [string]$Baseline = 'runtime-data/zen-shop-probe-user',
      [string[]]$Modes = @('base', 'native'), [int]$TimeoutSeconds = 240, [int]$Steps = 5150,
      [string]$Replay = 'tests/replays/native-proof/menu.csv')
$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$root = (Get-Location).Path.Replace('\', '/')
$exe = "$root/build/pvz-console-edition.exe"
$replayPath = if ([IO.Path]::IsPathRooted($Replay)) { $Replay.Replace('\', '/') } else { "$root/$Replay".Replace('\', '/') }
$out = if ([IO.Path]::IsPathRooted($OutputRoot)) { $OutputRoot } else { Join-Path (Get-Location).Path $OutputRoot }
$Baseline = if ([IO.Path]::IsPathRooted($Baseline)) { $Baseline } else { Join-Path (Get-Location).Path $Baseline }
if (Test-Path $out) { throw "Output root exists: $out" }
New-Item -ItemType Directory -Path $out | Out-Null
$result = [ordered]@{ schema = 1; steps = $Steps; exe_sha256 = (Get-FileHash $exe -Algorithm SHA256).Hash.ToLowerInvariant(); modes = [ordered]@{} }
foreach ($mode in $Modes) {
    $modeRuns = @()
    foreach ($n in 1..$Runs) {
        $dir = Join-Path $out "$mode-$n"
        New-Item -ItemType Directory -Path $dir | Out-Null
        Copy-Item -LiteralPath $Baseline -Destination (Join-Path $dir 'user') -Recurse
        $log = "$($dir.Replace('\','/'))/game.log"
        $args = @("--game_data_root=$root/assets", "--user_data_root=$($dir.Replace('\','/'))/user", "--cache_root=$($dir.Replace('\','/'))/cache",
            "--log_file=$log", '--log_flush_interval=1', '--log_max_size_mb=0', '--fullscreen=false', '--pvz_skip_intro=true',
            '--pvz_render_scale=1', '--pvz_mouse_cursor=true', '--pvz_input_trace=true', '--pvz_test_unlock=true',
            '--pvz_replay_controller=true', '--pvz_vsync=false', '--pvz_pause_on_focus_loss=false', '--pvz_cursor_mode=pc',
            '--pvz_controller_glyphs=xbox', '--pvz_deterministic_seed=42', '--pvz_deterministic_clock=1792195200',
            '--pvz_replay_frame_locked=true', "--pvz_input_replay=$replayPath")
        if ($mode -eq 'native') { $args += @('--pvz_native_render=true', '--pvz_native_audio=true', '--pvz_native_io=true') }
        $si = [Diagnostics.ProcessStartInfo]::new($exe)
        $si.WorkingDirectory = $root; $si.UseShellExecute = $false; $si.CreateNoWindow = $true
        $si.Arguments = ($args | ForEach-Object { '"' + $_.Replace('"', '\"') + '"' }) -join ' '
        $p = [Diagnostics.Process]::Start($si)
        $w = [Diagnostics.Stopwatch]::StartNew()
        $cold = $null; $done = $null; $cpu = $null
        try {
            while ($w.Elapsed.TotalSeconds -lt $TimeoutSeconds -and -not $p.HasExited) {
                Start-Sleep -Milliseconds 100
                if (-not (Test-Path $log)) { continue }
                $text = $null
                try {
                    $fs = [IO.File]::Open($log, 'Open', 'Read', 'ReadWrite,Delete'); $sr = [IO.StreamReader]::new($fs)
                    $text = $sr.ReadToEnd(); $sr.Dispose(); $fs.Dispose()
                } catch { continue }
                if ($null -eq $cold -and $text -match 'PvZ replay wait_title ready') { $cold = $w.Elapsed.TotalSeconds }
                if ($text -match 'PvZ frame replay completed ') { $done = $w.Elapsed.TotalSeconds; $p.Refresh(); $cpu = $p.TotalProcessorTime.TotalSeconds; break }
            }
        } finally { if (-not $p.HasExited) { $p.Kill(); $p.WaitForExit() } }
        if ($null -eq $done) { throw "Run $mode-$n did not complete (cold=$cold)" }
        $modeRuns += [ordered]@{ run = $n; wall_seconds = [math]::Round($done, 3); ms_per_step = [math]::Round($done * 1000 / $Steps, 3)
            cpu_seconds = [math]::Round($cpu, 3); cpu_cores = [math]::Round($cpu / $done, 3); cold_start_seconds = [math]::Round($cold, 3) }
        Write-Host ("{0}-{1}: wall {2:N3}s {3:N3} ms/step cpu {4:N3}s cold {5:N3}s" -f $mode, $n, $done, ($done * 1000 / $Steps), $cpu, $cold)
    }
    $avg = { param($k) [math]::Round((($modeRuns | ForEach-Object { $_[$k] }) | Measure-Object -Average).Average, 3) }
    $result.modes[$mode] = [ordered]@{ runs = $modeRuns; avg_wall_seconds = & $avg 'wall_seconds'; avg_ms_per_step = & $avg 'ms_per_step'
        avg_cpu_seconds = & $avg 'cpu_seconds'; avg_cpu_cores = & $avg 'cpu_cores'; avg_cold_start_seconds = & $avg 'cold_start_seconds' }
}
$result | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath (Join-Path $out 'benchmark.json') -Encoding utf8
Write-Host "Wrote $out/benchmark.json"
