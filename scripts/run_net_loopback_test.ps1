[CmdletBinding()]
param(
    [ValidateSet('all', 'soak', 'reconnect', 'coop', 'coopmixed', 'versus', 'dualmouse', 'diffprofile', 'impaired', 'relay', 'desync', 'profileguard', 'profileinvalid', 'profilenew', 'profileboard', 'profileretry', 'lobby')]
    [string]$Scenario = 'all',
    [uint32]$Delay = 3,
    [uint32]$HashInterval = 1,
    [ValidateRange(5000, 1000000)][int]$StressFrames = 36000,
    [ValidateRange(4, 200)][int]$Cycles = 16,
    [int]$TimeoutSeconds = 120,
    [string]$BuildDirectory = 'build',
    [switch]$VSync
)

$ErrorActionPreference = 'Stop'
$maxLogFiles = 100  # 500 MB per process, the SDK maximum; long runs must keep their first lines
Set-Location (Split-Path $PSScriptRoot -Parent)

$exe = [System.IO.Path]::GetFullPath((Join-Path $BuildDirectory 'pvz-console-edition.exe'))
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Missing executable: $exe. Run build.bat first."
}
$relayExe = [System.IO.Path]::GetFullPath((Join-Path $BuildDirectory 'pvz-udp-relay.exe'))
$baselineUser = [System.IO.Path]::GetFullPath('runtime-data/zen-shop-probe-user')
if (-not (Test-Path -LiteralPath $baselineUser)) {
    throw "Missing baseline profile: $baselineUser"
}

$runRoot = Join-Path (Get-Location) ('runtime-data/net-loopback/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff') + "-$PID")
New-Item -ItemType Directory -Path $runRoot -Force | Out-Null

if ($Scenario -in 'soak','reconnect') {
    . "$PSScriptRoot/net_resource_samples.ps1"
    if (!$PSBoundParameters.ContainsKey('TimeoutSeconds')) {
        $TimeoutSeconds = 120 + $(if ($Scenario -eq 'soak') { [int]($StressFrames / 50) } else { 16 * $Cycles })
    }
    Write-Host "Resource samples in $runRoot"
}

# The game rotates its log at 5 MB: name.1.log is newer than name.2.log and
# name.log is the newest. Oldest part first, so marker order is preserved.
function Get-LogParts([string]$Path) {
    $item = [IO.FileInfo]$Path
    $rotated = '^' + [regex]::Escape($item.BaseName) + '\.(\d+)' + [regex]::Escape($item.Extension) + '$'
    $older = @(Get-ChildItem -LiteralPath $item.DirectoryName -File | Where-Object { $_.Name -match $rotated } |
        Sort-Object { [int][regex]::Match($_.Name, $rotated).Groups[1].Value } -Descending)
    if ($older.Count -ge $maxLogFiles) { throw "Log exceeded $maxLogFiles rotated files, its start may be lost: $Path" }
    $older | ForEach-Object { $_.FullName }
    if (Test-Path -LiteralPath $Path) { $Path }
}

function Read-RunLog([string]$Path) {
    (Get-LogParts $Path | ForEach-Object { [IO.File]::ReadAllText($_) }) -join ''
}

function Get-ClientSaveSnapshot([string]$Directory) {
    Get-ChildItem -LiteralPath $Directory -Recurse -File |
        Where-Object { $_.Name -match '^(game_\d+\.dat|63E83FF[DEF]|__thumbnail\.png|pvz_savegame\.dat\.header)$' } |
        Sort-Object FullName | ForEach-Object {
            $hash = (Get-FileHash -LiteralPath $_.FullName).Hash
            "$($_.FullName) $($_.LastWriteTimeUtc.Ticks) $hash"
        }
}

# Exercise the UI after the guest has already loaded a profile. No CLI host,
# join, seed or clock flags. Both games negotiate each session through F9.
function Invoke-LobbyReplay {
    param([string[]]$Names)
    $stress = $Scenario -eq 'reconnect'
    $expected = if ($stress) { $Cycles } else { 2 }
    $processes = @{}
    $logs = @{}
    try {
        foreach ($name in $Names) {
            $dir = Join-Path $runRoot $name
            New-Item -ItemType Directory -Path $dir | Out-Null
            Copy-Item -LiteralPath $baselineUser -Destination "$dir/user" -Recurse
            if ($name -eq 'host') {
                $summary = [IO.File]::ReadAllBytes("$dir/user/584109FF/profile/User/63E83FFF")
                $hostLevel = [Net.IPAddress]::NetworkToHostOrder([BitConverter]::ToInt32($summary, 4))
            }
            if ($name -eq 'join') { $before = @(Get-ClientSaveSnapshot "$dir/user") }
            $logs[$name] = "$dir/play.log"
            $replay = "tests/replays/lobby_$name.csv"
            if ($stress) {
                $replay = "$dir/reconnect.csv"
                Write-ReconnectReplay $name $replay $Cycles
            }
            $arguments = @('--game_data_root=assets', "--user_data_root=$dir/user", "--cache_root=$dir/cache",
                "--log_file=$dir/play.log", "--log_max_files=$maxLogFiles", '--log_flush_interval=1', '--pvz_skip_intro=true',
                '--pvz_input_trace=true', '--pvz_pause_on_focus_loss=false', '--pvz_mouse_cursor=true',
                '--pvz_replay_controller=true', '--pvz_net_hash_interval=1', "--pvz_net_desync_dump=$dir/desync.json",
                "--pvz_input_replay=$replay")
            $processes[$name] = Start-Process -FilePath $exe -ArgumentList $arguments -PassThru -WindowStyle Hidden
        }
        $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
        $nextSample = Get-Date
        foreach ($name in $Names) {
            do {
                Start-Sleep -Milliseconds 250
                if ($stress -and (Get-Date) -ge $nextSample) {
                    Write-NetResourceSample @{host=$processes.host;client=$processes.join} "$runRoot/resources.csv"
                    $nextSample = (Get-Date).AddSeconds(1)
                }
                if ($processes[$name].HasExited -or (Get-Date) -gt $deadline) {
                    throw "Lobby $name exited early or timed out. See $runRoot"
                }
            } until ((Test-Path $logs[$name]) -and
                     (Select-String -Quiet -ErrorAction SilentlyContinue -LiteralPath @(Get-LogParts $logs[$name]) -Pattern 'PvZ replay completed'))
        }
    } finally {
        foreach ($p in $processes.Values) {
            if (!$p.HasExited) { [void]$p.CloseMainWindow() }
        }
        foreach ($p in $processes.Values) {
            if (!$p.WaitForExit(6000)) { $p.Kill(); $p.WaitForExit() }
        }
    }
    foreach ($name in $Names) {
        $text = Read-RunLog $logs[$name]
        if ($processes[$name].ExitCode -ne 0 -or $text -match '\[critical\]|timed out|desync at|Unhandled guest') {
            throw "Lobby $name failed. See $runRoot"
        }
        if ($name -eq 'setup') {
            foreach ($pattern in @('rejected field', 'host waiting', 'cancelled', 'page 4', 'page 3')) {
                if ($text -notmatch "PvZ lobby $pattern") { throw "Missing $pattern in $runRoot" }
            }
            if ([regex]::Matches($text, 'PvZ lobby closed').Count -ne 3) { throw "Dialog leak in $runRoot" }
        } else {
            if ([regex]::Matches($text, 'PvZ net summary:.*hashes=[1-9]\d+ desyncs=0').Count -ne $expected -or
                [regex]::Matches($text, 'PvZ net summary:').Count -ne $expected) {
                throw "Expected $expected clean connections in $runRoot"
            }
            $seeds = @([regex]::Matches($text, 'PvZ lobby synchronized seed \d+') | ForEach-Object { $_.Value })
            if ($name -eq 'host') {
                $hostSeeds = $seeds
                if ([regex]::Matches($text, 'PvZ lobby status closed').Count -ne $expected) { throw "F9 status failed" }
            } elseif ($seeds.Count -ne $expected -or ($seeds -join ',') -ne ($hostSeeds -join ',')) {
                throw "Session seeds differ in $runRoot"
            }
        }
    }
    if ($Names -contains 'join') {
        $offset = 0
        for ($index = 0; $index -lt $expected; $index++) {
            $level = if ($index % 2) { 11 } else { 7 }
            foreach ($marker in "PvZ replay fixture Adventure level $level",
                                "PvZ lobby applied host profile: adventure=$hostLevel ",
                                'PvZ lobby synchronized seed', 'PvZ net summary: role=client',
                                "PvZ net restored local profile: adventure=$level ") {
                $offset = $text.IndexOf($marker, $offset)
                if ($offset -lt 0) { throw "Missing F9 profile step: $marker in $runRoot" }
                $offset += $marker.Length
            }
        }
        $after = @(Get-ClientSaveSnapshot "$runRoot/join/user")
        if ($before.Count -lt 3 -or (Compare-Object $before $after)) { throw "Client saves changed in $runRoot" }
    }
    if ($stress) {
        & python -I scripts/analyze_net_resources.py $runRoot --cycles $Cycles | Out-Host
        if ($LASTEXITCODE) { throw "Resource verification failed in $runRoot" }
        Write-Host "PASS F9: $Cycles sessions, $($before.Count) client files unchanged"
        return @{scenario='reconnect'; passed=$true; cycles=$Cycles; files_checked=$before.Count; dir=$runRoot}
    }
    Write-Host "PASS F9: $Names"
    return @{ scenario = "lobby-$($Names[0])"; dir = $runRoot }
}

function Invoke-LoopbackScenario {
    param(
        [string]$Name,
        [int]$Port,
        [string]$ReplayP1,
        [string]$ReplayP2,
        [int]$StateFrames,
        [int]$HostMutateFrame = 0,
        [bool]$ExpectDesync = $false,
        [bool]$EmptyClientProfile = $false,
        [bool]$TestUnlock = $true,
        [int]$ProxyPort = 0,
        [int]$RelayPort = 0,
        [string]$RelayRoom = ''
    )

    Write-Host "=== Running loopback scenario: $Name (port=$Port, delay=$Delay, hash_interval=$HashInterval, frames=$StateFrames, relay=$RelayPort, emptyClient=$EmptyClientProfile) ==="
    $dir = Join-Path $runRoot $Name
    $hostUser = Join-Path $dir 'host-user'
    $clientUser = Join-Path $dir 'client-user'
    New-Item -ItemType Directory -Path $dir -Force | Out-Null
    Copy-Item -LiteralPath $baselineUser -Destination $hostUser -Recurse
    if ($EmptyClientProfile) {
        New-Item -ItemType Directory -Path $clientUser -Force | Out-Null
    } else {
        Copy-Item -LiteralPath $baselineUser -Destination $clientUser -Recurse
    }

    $hostState = Join-Path $dir 'host-state.jsonl'
    $clientState = Join-Path $dir 'client-state.jsonl'
    $hostLog = Join-Path $dir 'host.log'
    $clientLog = Join-Path $dir 'client.log'
    $hostDesyncDump = Join-Path $dir 'host-desync.json'
    $clientDesyncDump = Join-Path $dir 'client-desync.json'

    $coop = $Name -in 'coop','coopmixed'
    # Exercise different render schedules with the same lockstep inputs.
    $hostVSync = $VSync.IsPresent -or $Name -eq 'coopmixed'
    $clientVSync = $VSync.IsPresent -and $Name -ne 'coopmixed'
    $commonArgs = @(
        "--game_data_root=$([System.IO.Path]::GetFullPath('assets'))",
        "--pvz_net_delay=$Delay",
        "--pvz_net_hash_interval=$HashInterval",
        "--pvz_net_desync_action=abort",
        "--pvz_net_stun_server=",
        "--pvz_test_unlock=$($TestUnlock.ToString().ToLower())",
        "--pvz_skip_intro=true",
        "--pvz_frame_limit=240",
        "--pvz_mouse_cursor=true",
        "--pvz_cursor_mode=pc",
        "--pvz_replay_frame_locked=true",
        "--pvz_replay_controller=true",
        "--pvz_deterministic_seed=42",
        "--pvz_deterministic_clock=1792195200"
    )

    $clientFrames = $StateFrames
    if ($Name -eq 'profileboard') {
        $clientFrames = 1850
        $commonArgs += @('--pvz_test_start=mode=51', '--pvz_input_trace=true')
        $before = @(Get-ClientSaveSnapshot $clientUser)
    }
    if ($Name -in 'profileinvalid', 'profilenew', 'profileguard', 'profileretry') {
        $clientFrames = 1650
        $commonArgs += '--pvz_input_trace=true'
        $summaryFile = Join-Path $clientUser '584109FF/profile/User/63E83FFF'
    }
    if ($Name -eq 'profileretry') {
        $commonArgs += '--log_flush_interval=1'
        $corrected = [IO.File]::ReadAllBytes($summaryFile)
        ([byte[]](0,0,0,13)).CopyTo($corrected, 4)
        $repaired = $false
    }
    if ($Name -in 'profileinvalid','profileretry') {
        [IO.File]::WriteAllBytes($summaryFile, [byte[]](0,0,0,19))
        $before = @(Get-ClientSaveSnapshot $clientUser)
    }
    if ($Name -eq 'profileguard') {
        # Distinguish the client's local Adventure progress and balance from the host.
        $original = [IO.File]::ReadAllBytes($summaryFile)
        ([byte[]](0,0,48,57)).CopyTo($original, 8)
        ([byte[]](0,0,0,7)).CopyTo($original, 4)
        [IO.File]::WriteAllBytes($summaryFile, $original)
        $before = @(Get-ClientSaveSnapshot $clientUser)
        if ($before.Count -lt 3) { throw 'Profile protection requires a populated test profile' }
    }
    if ($coop -or $Name -in 'versus','diffprofile','impaired','relay','dualmouse','soak') {
        $commonArgs += '--pvz_input_trace=true'
    }
    $relayProc = $null
    if ($RelayPort -gt 0) {
        if (-not (Test-Path -LiteralPath $relayExe)) {
            throw "Missing relay executable: $relayExe. Run build.bat first."
        }
        $relayProc = Start-Process -FilePath $relayExe -ArgumentList @("$RelayPort", $RelayRoom) -PassThru -WindowStyle Hidden
        Start-Sleep -Milliseconds 250
        $commonArgs += "--pvz_net_relay=127.0.0.1:$RelayPort"
        $commonArgs += "--pvz_net_room=$RelayRoom"
    }

    $hostArgs = @(
        "--pvz_vsync=$($hostVSync.ToString().ToLowerInvariant())",
        "--user_data_root=$hostUser",
        "--cache_root=$dir/host-cache",
        "--log_file=$hostLog",
        "--log_max_files=$maxLogFiles",
        "--pvz_net_host=$Port",
        "--pvz_net_desync_dump=$hostDesyncDump",
        "--pvz_input_replay=$([System.IO.Path]::GetFullPath($ReplayP1))",
        "--pvz_state_frames=$StateFrames",
        "--pvz_state_dump=$hostState"
    ) + $commonArgs
    if ($HostMutateFrame -gt 0) {
        $hostArgs += "--pvz_state_mutate_frame=$HostMutateFrame"
    }

    $joinPort = if ($ProxyPort) { $ProxyPort } else { $Port }
    $joinArg = if ($RelayPort -gt 0) { "--pvz_net_join=relay" } else { "--pvz_net_join=127.0.0.1:$joinPort" }
    $clientArgs = @(
        "--pvz_vsync=$($clientVSync.ToString().ToLowerInvariant())",
        "--user_data_root=$clientUser",
        "--cache_root=$dir/client-cache",
        "--log_file=$clientLog",
        "--log_max_files=$maxLogFiles",
        $joinArg,
        "--pvz_net_desync_dump=$clientDesyncDump",
        "--pvz_input_replay=$([System.IO.Path]::GetFullPath($ReplayP2))",
        "--pvz_state_frames=$clientFrames",
        "--pvz_state_dump=$clientState"
    ) + $commonArgs

    $proxy = $null
    try {
        if ($ProxyPort) {
            $lossLog = Join-Path $dir 'loss.log'
            $proxy = Start-Process -FilePath python -ArgumentList @('-I', 'tests/net_loopback_impair.py', $ProxyPort, $Port) `
                -RedirectStandardOutput $lossLog -PassThru -WindowStyle Hidden
            $ready = (Get-Date).AddSeconds(5)
            while (!(Select-String -Quiet -LiteralPath $lossLog -Pattern '^ready$')) {
                if ($proxy.HasExited -or (Get-Date) -ge $ready) { throw 'Loopback proxy failed to bind' }
                Start-Sleep -Milliseconds 50
            }
        }
        $hostProc = Start-Process -FilePath $exe -ArgumentList $hostArgs -PassThru -WindowStyle Hidden
        Start-Sleep -Milliseconds 350
        $clientProc = Start-Process -FilePath $exe -ArgumentList $clientArgs -PassThru -WindowStyle Hidden

        $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
        $nextSample = Get-Date
        while ((-not $hostProc.HasExited -or -not $clientProc.HasExited) -and (Get-Date) -lt $deadline) {
            Start-Sleep -Milliseconds 200
            if ($Name -eq 'soak' -and (Get-Date) -ge $nextSample) {
                Write-NetResourceSample @{host=$hostProc;client=$clientProc} "$dir/resources.csv"
                $nextSample = (Get-Date).AddSeconds(1)
            }
            if ($Name -eq 'profileretry' -and !$repaired -and (Test-Path $clientLog) -and
                (Select-String -Quiet -ErrorAction SilentlyContinue -LiteralPath @(Get-LogParts $clientLog) -Pattern 'net local profile unavailable')) {
                [IO.File]::WriteAllBytes($summaryFile, $corrected)
                $repaired = $true
            }
        }

        $timedOut = $false
        if (-not $hostProc.HasExited) {
            $timedOut = $true
            Stop-Process -Id $hostProc.Id -Force -ErrorAction SilentlyContinue
        }
        if (-not $clientProc.HasExited) {
            $timedOut = $true
            Stop-Process -Id $clientProc.Id -Force -ErrorAction SilentlyContinue
        }

        $hostProc.WaitForExit()
        $clientProc.WaitForExit()
        $hostExit = $hostProc.ExitCode
        $clientExit = $clientProc.ExitCode
    } finally {
        if ($proxy -and -not $proxy.HasExited) {
            Stop-Process -Id $proxy.Id -Force -ErrorAction SilentlyContinue
        }
        if ($relayProc -and -not $relayProc.HasExited) {
            Stop-Process -Id $relayProc.Id -Force -ErrorAction SilentlyContinue
        }
    }

    $hostText = Read-RunLog $hostLog
    $clientText = Read-RunLog $clientLog

    if ($coop -and ($hostText -notmatch 'PvZ lobby status opened' -or
        $hostText -notmatch 'PvZ lobby status closed' -or $clientText -match 'PvZ lobby status opened')) {
        throw "Local F9 status did not open and close exclusively on P1. See $dir"
    }
    $hostSummary = ([regex]::Match($hostText, 'PvZ net summary:[^\r\n]+')).Value
    $clientSummary = ([regex]::Match($clientText, 'PvZ net summary:[^\r\n]+')).Value
    Write-Host "  Host exit=$hostExit | $hostSummary"
    Write-Host "  Client exit=$clientExit | $clientSummary"

    if ($timedOut) {
        throw "Scenario '$Name' timed out after ${TimeoutSeconds}s (hostExit=$hostExit, clientExit=$clientExit)"
    }

    if ($ExpectDesync) {
        $desyncLogged = ($hostText -match 'PvZ net desync at tick') -or ($clientText -match 'PvZ net desync at tick')
        $dumpExists = (Test-Path $hostDesyncDump) -or (Test-Path $clientDesyncDump)
        if (-not $desyncLogged) {
            throw "Negative control '$Name' FAILED: desync was not logged!"
        }
        if (-not $dumpExists) {
            throw "Negative control '$Name' FAILED: diagnostic desync dump file was not created!"
        }
        if ($hostExit -eq 0 -and $clientExit -eq 0) {
            throw "Negative control '$Name' FAILED: neither process aborted with non-zero exit code!"
        }
        Write-Host "  PASS (negative control): desync detected, aborted (host=$hostExit, client=$clientExit), dump saved."
        return [ordered]@{
            scenario = $Name
            passed = $true
            expect_desync = $true
            host_exit = $hostExit
            client_exit = $clientExit
            desync_logged = $desyncLogged
            host_dump = (Test-Path $hostDesyncDump)
            client_dump = (Test-Path $clientDesyncDump)
            host_summary = $hostSummary
            client_summary = $clientSummary
        }
    }

    if ($hostExit -ne 0 -or $clientExit -ne 0) {
        throw "Scenario '$Name' failed: non-zero exit code (host=$hostExit, client=$clientExit). See $dir"
    }
    if ($hostText -match 'PvZ net desync at tick' -or $clientText -match 'PvZ net desync at tick') {
        throw "Scenario '$Name' failed: desync detected in logs!"
    }
    if ($Name -eq 'profileboard') {
        $offset = 0
        foreach ($marker in 'net applied host profile blobs', 'input screen Board',
                            'net local profile restoration pending', 'input screen LawnDialog',
                            'input screen NewOptionsDialog', 'input screen SavingProfileDialog',
                            'input screen MainMenu', 'net restored local profile') {
            $offset = $clientText.IndexOf($marker, $offset)
            if ($offset -lt 0) { throw "Missing board disconnect step: $marker" }
            $offset += $marker.Length
        }
        $after = @(Get-ClientSaveSnapshot $clientUser)
        if ($clientText.Contains('native I/O profile write ok') -or (Compare-Object $before $after)) {
            throw 'Client files changed while leaving the network board'
        }
        Write-Host "  PASS: deferred restore until the board closed, $($before.Count) client files unchanged"
        return @{scenario=$Name;passed=$true;dir=$dir}
    }
    if ($Name -eq 'profileretry') {
        $offset = 0
        foreach ($marker in 'net local profile unavailable', 'input screen LawnDialog',
                            'replay key_down 120', 'input screen MainMenu', 'replay key_down 120',
                            'net restored local profile: adventure=13 ', 'lobby page 0', 'lobby closed') {
            $offset = $clientText.IndexOf($marker, $offset)
            if ($offset -lt 0) { throw "Missing F9 retry step: $marker" }
            $offset += $marker.Length
        }
        if (!$repaired -or $clientText.Contains('native I/O profile write ok') -or
            [regex]::Matches($clientText, 'PvZ lobby visible true').Count -ne 1) {
            throw 'Unexpected write or lobby activation during the warning'
        }
        Write-Host '  PASS: F9 retried the repaired file after closing the warning'
        return @{scenario=$Name;passed=$true;dir=$dir}
    }
    if ($Name -eq 'profileinvalid') {
        $after = @(Get-ClientSaveSnapshot $clientUser)
        if ($clientText -notmatch 'net local profile unavailable' -or
            $clientText -notmatch 'input screen LawnDialog' -or
            $clientText -match 'saving enabled|native I/O profile write ok' -or
            (Compare-Object $before $after)) { throw 'Corrupt local profile was not protected' }
        Write-Host '  PASS: incomplete profile left protected'
        return @{scenario=$Name;passed=$true;dir=$dir}
    }
    if ($Name -eq 'profilenew') {
        if ($clientText -notmatch 'net restored local profile: adventure=0 coins=0 saving enabled' -or
            $clientText -notmatch 'native I/O profile write ok') { throw 'Fresh client did not reset' }
        $saved = [IO.File]::ReadAllBytes($summaryFile)
        if ($saved.Length -ne 850 -or ($saved[8..11] -join ',') -ne '0,0,0,0') {
            throw 'Unexpected balance for new client'
        }
        Write-Host '  PASS: new client initialized without host progress'
        return @{scenario=$Name;passed=$true;dir=$dir}
    }
    if ($Name -eq 'profileguard') {
        $offset = 0
        foreach ($marker in 'net applied host profile blobs', 'net local profile restoration pending',
                            'net restored local profile: adventure=7 coins=12345 saving enabled',
                            'input screen SettingsDialog', 'dialog activate button 3', 'input screen MainMenu') {
            $offset = $clientText.IndexOf($marker, $offset)
            if ($offset -lt 0) { throw "Missing profile restoration step: $marker" }
            $offset += $marker.Length
        }
        $write = $clientText.IndexOf('native I/O profile write ok')
        if ($write -lt $clientText.IndexOf('net restored local profile')) {
            throw 'Missing local write, or write attempted before profile restoration'
        }
        $after = @(Get-ClientSaveSnapshot $clientUser)
        $excludeSettings = { $_ -notmatch '63E83FF[DEF] ' }
        if (Compare-Object @($before | Where-Object $excludeSettings) @($after | Where-Object $excludeSettings)) {
            throw 'Saved game changed during profile restoration'
        }
        $saved = [IO.File]::ReadAllBytes($summaryFile)
        if (($saved[4..19] -join ',') -ne ($original[4..19] -join ',')) {
            throw 'Local write persisted the wrong progress or balance'
        }
        Write-Host "  PASS: restored client progress, resumed local writes and preserved saved games"
        return [ordered]@{scenario=$Name;passed=$true;host_exit=$hostExit;client_exit=$clientExit;
                         files_checked=$before.Count;host_summary=$hostSummary;client_summary=$clientSummary;dir=$dir}
    }
    if ($Name -in 'dualmouse','soak') {
        foreach ($marker in 'VS pick side click user 0 target 1 side -1 -> 1',
                            'VS pick side click user 1 target 0 side -1 -> 0',
                            'phase 2 sides 1,0 ready 1,1') {
            if (-not $hostText.Contains($marker) -or -not $clientText.Contains($marker)) {
                throw "Missing VS side selection on host or client: $marker"
            }
        }
        # Identical state dumps can also mean both peers dropped both clicks.
        foreach ($click in '0 user 0 point 720,300','0 user 0 point 690,420',
                           '1 user 1 point 360,260','1 user 1 point 460,380') {
            $marker = "PvZ net mouse dispatch slot $click"
            if (-not $hostText.Contains($marker) -or -not $clientText.Contains($marker)) {
                throw "Missing dual mouse event on host or client: $marker"
            }
        }
    }
    if ($ProxyPort) {
        $loss = Get-Content -LiteralPath $lossLog
        if ('lost welcome' -notin $loss -or @($loss -eq 'lost profile').Count -ne 2 -or
            @($loss -eq 'lost input host').Count -ne 20 -or @($loss -eq 'lost input client').Count -ne 20 -or
            'retry host' -notin $loss -or 'retry client' -notin $loss) {
            throw "Loss and recovery sequence incomplete. See $lossLog"
        }
    }
    if ($RelayPort -gt 0 -and ($hostSummary -notmatch 'relay=true' -or $clientSummary -notmatch 'relay=true')) {
        throw "Scenario '$Name' failed: relay=true not confirmed in summaries!"
    }
    if ($EmptyClientProfile) {
        if ($clientText -notmatch 'PvZ net applied host profile blobs') {
            throw "Scenario '$Name' failed: client did not apply host profile blobs!"
        }
        $clientSaveFiles = Get-ChildItem -LiteralPath $clientUser -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^(game_\d+\.dat|63E83FF[DEF])$' }
        if ($clientSaveFiles.Count -gt 0) {
            throw "Scenario '$Name' failed: client disk save/profile was created/overwritten during network session!"
        }
    }

    $compareOut = Join-Path $dir 'compare.json'
    & python -I scripts/compare_state_dumps.py $hostState $clientState --output $compareOut | Out-Null
    $compareExit = $LASTEXITCODE
    $compare = Get-Content $compareOut -Raw | ConvertFrom-Json
    if ($compareExit -ne 0 -or -not $compare.equal -or $compare.differing_frames -ne 0) {
        throw "Scenario '$Name' state dumps diverged! First diff: $($compare.first_difference | ConvertTo-Json -Compress)"
    }
    if ($coop) {
        # Equal dumps alone can hide a load that slipped by a tick on both
        # peers. In this fixture the first update after mode selection must
        # already show the paused board and the second-player dialog.
        $transition = @(Get-Content -LiteralPath $hostState |
            Where-Object { $_ -match '"mode"\s*:\s*79\b' } | Select-Object -First 2 |
            ForEach-Object { $_ | ConvertFrom-Json })
        if ($transition.Count -ne 2 -or $transition[0].scene -ne 7 -or $transition[0].board -or
            $transition[1].frame -ne ($transition[0].frame + 1) -or $transition[1].scene -ne 2 -or
            !$transition[1].board -or !$transition[1].paused -or $transition[1].root_vtable -ne 0x820C0A8CL) {
            throw "Late or missing co-op join dialog in '$Name'. See $dir"
        }
        Write-Host "  Co-op join dialog at frame $($transition[1].frame)"
    }
    # Both processes can sit on the same help or side-selection screen with
    # identical state and a live Board. Prove that the match actually ran.
    $mode = if ($coop) { '79' } else { '76' }
    $minimum = if ($Name -eq 'soak') { 1000 } else { 500 }
    $active = [int]$compare.a.active_modes.$mode
    if ($compare.a.frames -ne $StateFrames -or $active -lt $minimum) {
        throw "Scenario '$Name' incomplete: $active active frames in mode $mode, expected at least $minimum. See $dir"
    }
    if ($Name -notin 'dualmouse','soak' -and [int]$compare.a.active_plant_gains.$mode -lt 1) {
        throw "No new plant during active gameplay for '$Name'. See $dir"
    }
    foreach ($side in 'host','client') {
        $log = if ($side -eq 'host') { $hostText } else { $clientText }
        $sync = if ($side -eq 'host') { $hostVSync } else { $clientVSync }
        if (($sync -and ($log -notmatch 'PvZ display synchronization: true' -or
                         $log -notmatch 'Hz display, a frame every')) -or
            (!$sync -and $Name -eq 'coopmixed' -and $log -notmatch 'PvZ display synchronization: false')) {
            throw "Unexpected display synchronization for $side in '$Name'. See $dir"
        }
        if (!$log.Contains('PvZ frame replay completed') -or $log -match 'timed out|Unhandled guest|\[critical\]') {
            throw "Incomplete replay for '$Name'. See $dir"
        }
        if ($coop -and !$log.Contains('PvZ net co-op board load mode 79 pending 0 status ')) {
            throw "Co-op board load did not finish in the initiating update for $side. See $dir"
        }
        if ($Name -in 'dualmouse','soak') { continue }
        $setup = if ($coop) { 'local chooser selected 8 banks 4,4 ready 1' } else { 'phase 2 sides 1,0 ready 1,1' }
        if (!$log.Contains($setup)) { throw "Missing $setup in '$Name'. See $dir" }
        foreach ($player in 0,1) {
            if (!$log.Contains("native board pad button 6 routed user $player scene 3")) {
                throw "No in-game A press for user $player in '$Name'. See $dir"
            }
        }
    }

    if ($Name -eq 'soak') {
        & python -I scripts/analyze_net_resources.py $dir | Out-Host
        if ($LASTEXITCODE) { throw "Resource verification failed in $dir" }
    }
    Write-Host "  PASS: frames=$($compare.a.frames), board_frames=$($compare.a.board_frames), peak=$($compare.a.peak_counts | ConvertTo-Json -Compress), differing_frames=0"
    return [ordered]@{
        scenario = $Name
        passed = $true
        host_exit = $hostExit
        client_exit = $clientExit
        frames = $compare.a.frames
        board_frames = $compare.a.board_frames
        playing_modes = $compare.a.playing_modes
        active_modes = $compare.a.active_modes
        active_plant_gains = $compare.a.active_plant_gains
        peak_counts = $compare.a.peak_counts
        differing_frames = $compare.differing_frames
        host_summary = $hostSummary
        client_summary = $clientSummary
        dir = $dir
    }
}

$results = @()
if ($Scenario -eq 'soak') {
    foreach ($player in 'p1','p2') {
        $baseReplay = Get-Content "tests/replays/net_loopback_dualmouse_$player.csv"
        $moves = for ($step = 4600; $step -lt $StressFrames; $step += 50) {
            $x = 160 + ($step % 500)
            if ($player -eq 'p2') { $x = 800 - $x }
            "$step,$x,300,move"
        }
        ($baseReplay + $moves) | Set-Content -Encoding ascii -LiteralPath "$runRoot/$player.csv"
    }
    $results += Invoke-LoopbackScenario -Name 'soak' -Port 27376 -StateFrames $StressFrames `
        -ReplayP1 "$runRoot/p1.csv" -ReplayP2 "$runRoot/p2.csv"
}
if ($Scenario -eq 'all' -or $Scenario -eq 'coop') {
    $results += Invoke-LoopbackScenario -Name 'coop' -Port 27115 `
        -ReplayP1 'tests/replays/net_loopback_coop_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_coop_p2.csv' `
        -StateFrames 5100
}
if ($Scenario -in 'all','coopmixed') {
    $results += Invoke-LoopbackScenario -Name 'coopmixed' -Port 27124 `
        -ReplayP1 'tests/replays/net_loopback_coop_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_coop_p2.csv' `
        -StateFrames 5100
}
if ($Scenario -eq 'all' -or $Scenario -eq 'versus') {
    $results += Invoke-LoopbackScenario -Name 'versus' -Port 27116 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 4650
}
if ($Scenario -eq 'all' -or $Scenario -eq 'dualmouse') {
    $results += Invoke-LoopbackScenario -Name 'dualmouse' -Port 27118 `
        -ReplayP1 'tests/replays/net_loopback_dualmouse_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_dualmouse_p2.csv' `
        -StateFrames 4400
}
if ($Scenario -eq 'all' -or $Scenario -eq 'diffprofile') {
    $results += Invoke-LoopbackScenario -Name 'diffprofile' -Port 27119 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 4650 -EmptyClientProfile $true -TestUnlock $true
}
if ($Scenario -eq 'all' -or $Scenario -eq 'impaired') {
    $results += Invoke-LoopbackScenario -Name 'impaired' -Port 27122 -ProxyPort 27123 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 4650 -EmptyClientProfile $true
}
if ($Scenario -eq 'all' -or $Scenario -eq 'relay') {
    $results += Invoke-LoopbackScenario -Name 'relay' -Port 27121 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 4650 -RelayPort 27120 -RelayRoom 'T38ROOM'
}
if ($Scenario -eq 'all' -or $Scenario -eq 'desync') {
    $results += Invoke-LoopbackScenario -Name 'desync_control' -Port 27117 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 4650 -HostMutateFrame 4100 -ExpectDesync $true
}

$port = 27371
foreach ($case in 'profileguard', 'profileinvalid', 'profilenew') {
    if ($Scenario -eq 'all' -or $Scenario -eq $case) {
        $results += Invoke-LoopbackScenario -Name $case -Port $port -StateFrames 180 `
            -EmptyClientProfile ($case -eq 'profilenew') `
            -ReplayP1 'tests/replays/net_loopback_profileguard_host.csv' `
            -ReplayP2 'tests/replays/net_loopback_profileguard_client.csv'
    }
    ++$port
}

if ($Scenario -eq 'all' -or $Scenario -eq 'profileretry') {
    $results += Invoke-LoopbackScenario -Name 'profileretry' -Port 27375 -StateFrames 180 `
        -ReplayP1 'tests/replays/net_loopback_profileguard_host.csv' `
        -ReplayP2 'tests/replays/net_loopback_profileretry_client.csv'
}

if ($Scenario -eq 'all' -or $Scenario -eq 'profileboard') {
    $results += Invoke-LoopbackScenario -Name 'profileboard' -Port 27374 -StateFrames 680 `
        -ReplayP1 'tests/replays/net_loopback_profileguard_host.csv' `
        -ReplayP2 'tests/replays/net_loopback_profileboard_client.csv'
}

if ($Scenario -eq 'reconnect') {
    $results += Invoke-LobbyReplay -Names @('host', 'join')
}

if ($Scenario -eq 'lobby' -or $Scenario -eq 'all') {
    $results += Invoke-LobbyReplay -Names @('setup')
    $results += Invoke-LobbyReplay -Names @('host', 'join')
}

$reportPath = Join-Path $runRoot 'summary.json'
$results | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $reportPath -Encoding utf8
Write-Host "All requested loopback scenarios PASSED. Summary: $reportPath"
