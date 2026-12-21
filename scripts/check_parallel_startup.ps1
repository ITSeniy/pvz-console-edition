# Windows integration check. Run from PowerShell 7 with the installed game data.
param([string]$Build = 'build', [ValidateRange(1,100)][int]$Pairs = 3)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$exe = (Resolve-Path (Join-Path $Build 'pvz-console-edition.exe')).Path
$run = Join-Path (Split-Path $exe) "parallel-$(Get-Date -Format 'yyyyMMdd-HHmmssfff')"
New-Item -ItemType Directory -Path $run | Out-Null
Write-Output $run
for ($index = 1; $index -le $Pairs; $index++) {
    $children = @()
    try {
        foreach ($side in 'original','native') {
            $dir = Join-Path $run "$index-$side"
            New-Item -ItemType Directory -Path "$dir/user","$dir/cache" | Out-Null
            $log = "$dir/play.log"
            $info = [Diagnostics.ProcessStartInfo]::new($exe)
            $info.WorkingDirectory = $root
            $info.UseShellExecute = $false
            $info.WindowStyle = [Diagnostics.ProcessWindowStyle]::Hidden
            $info.Environment.Remove('PVZ_TEST_IMPORT_DIALOG') | Out-Null
            foreach ($arg in @('--game_data_root=assets',"--user_data_root=$dir/user",
                    "--cache_root=$dir/cache","--log_file=$log",'--log_flush_interval=1',
                    '--pvz_skip_intro=true','--pvz_mouse_cursor=true','--pvz_input_trace=true',
                    '--pvz_pause_on_focus_loss=false','--pvz_render_scale=1','--fullscreen=false',
                    '--pvz_input_replay=tests/replays/settings_shortcut.csv',
                    "--pvz_native_b008=$(if ($side -eq 'native') {'true'} else {'false'})")) {
                $info.ArgumentList.Add($arg)
            }
            $children += @{Process=[Diagnostics.Process]::Start($info); Log=$log}
        }
        $timer = [Diagnostics.Stopwatch]::StartNew()
        do {
            Start-Sleep -Milliseconds 150
            $names = foreach ($child in $children) {
                if ($child.Process.HasExited) { throw "Early exit $($child.Process.ExitCode) in $($child.Log)" }
                if (!(Test-Path -LiteralPath $child.Log)) { continue }
                $text = Get-Content -Raw -LiteralPath $child.Log
                if ($text -match 'Unhandled guest|\[critical\]|timed out') { throw "Startup error in $($child.Log)" }
                if ($text -match 'PvZ replay wait_menu ready' -and
                    $text -match 'PvZ guest memory mapping (\S+)') { $Matches[1] }
            }
            if ($timer.Elapsed.TotalSeconds -gt 40) { throw "Menu timeout in pair $index" }
        } until (@($names).Count -eq 2)
        if ($names[0] -eq $names[1]) { throw "Guest memory shared across processes: $($names[0])" }
        Write-Output "Pair $index reached the menu with $names"
    } finally {
        foreach ($child in $children) {
            if (!$child.Process.HasExited) { $child.Process.CloseMainWindow() | Out-Null }
        }
        foreach ($child in $children) {
            if (!$child.Process.WaitForExit(6000)) { $child.Process.Kill(); $child.Process.WaitForExit() }
        }
    }
    foreach ($child in $children) {
        if ($child.Process.ExitCode -ne 0) { throw "Shutdown failed in $($child.Log)" }
    }
}
