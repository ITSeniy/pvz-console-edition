[CmdletBinding()]
param(
    [ValidateSet('all', 'coop', 'versus', 'dualmouse', 'diffprofile', 'relay', 'desync')]
    [string]$Scenario = 'all',
    [uint32]$Delay = 3,
    [uint32]$HashInterval = 1,
    [int]$TimeoutSeconds = 120
)

$ErrorActionPreference = 'Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)

$exe = [System.IO.Path]::GetFullPath('build/pvz-console-edition.exe')
if (-not (Test-Path -LiteralPath $exe)) {
    throw "Missing executable: $exe. Run build.bat first."
}
$relayExe = [System.IO.Path]::GetFullPath('build/pvz-udp-relay.exe')
$baselineUser = [System.IO.Path]::GetFullPath('runtime-data/zen-shop-probe-user')
if (-not (Test-Path -LiteralPath $baselineUser)) {
    throw "Missing baseline profile: $baselineUser"
}

$runRoot = Join-Path (Get-Location) ('runtime-data/net-loopback/' + (Get-Date -Format 'yyyyMMdd-HHmmss-fff'))
New-Item -ItemType Directory -Path $runRoot -Force | Out-Null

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

    $commonArgs = @(
        "--game_data_root=$([System.IO.Path]::GetFullPath('assets'))",
        "--pvz_net_delay=$Delay",
        "--pvz_net_hash_interval=$HashInterval",
        "--pvz_net_desync_action=abort",
        "--pvz_net_stun_server=",
        "--pvz_test_unlock=$($TestUnlock.ToString().ToLower())",
        "--pvz_skip_intro=true",
        "--pvz_vsync=false",
        "--pvz_frame_limit=240",
        "--pvz_mouse_cursor=true",
        "--pvz_cursor_mode=pc",
        "--pvz_replay_frame_locked=true",
        "--pvz_replay_controller=true",
        "--pvz_deterministic_seed=42",
        "--pvz_deterministic_clock=1792195200",
        "--pvz_state_frames=$StateFrames"
    )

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
        "--user_data_root=$hostUser",
        "--log_file=$hostLog",
        "--pvz_net_host=$Port",
        "--pvz_net_desync_dump=$hostDesyncDump",
        "--pvz_input_replay=$([System.IO.Path]::GetFullPath($ReplayP1))",
        "--pvz_state_dump=$hostState"
    ) + $commonArgs
    if ($HostMutateFrame -gt 0) {
        $hostArgs += "--pvz_state_mutate_frame=$HostMutateFrame"
    }

    $joinArg = if ($RelayPort -gt 0) { "--pvz_net_join=relay" } else { "--pvz_net_join=127.0.0.1:$Port" }
    $clientArgs = @(
        "--user_data_root=$clientUser",
        "--log_file=$clientLog",
        $joinArg,
        "--pvz_net_desync_dump=$clientDesyncDump",
        "--pvz_input_replay=$([System.IO.Path]::GetFullPath($ReplayP2))",
        "--pvz_state_dump=$clientState"
    ) + $commonArgs

    try {
        $hostProc = Start-Process -FilePath $exe -ArgumentList $hostArgs -PassThru
        Start-Sleep -Milliseconds 350
        $clientProc = Start-Process -FilePath $exe -ArgumentList $clientArgs -PassThru

        $deadline = (Get-Date).AddSeconds($TimeoutSeconds)
        while ((-not $hostProc.HasExited -or -not $clientProc.HasExited) -and (Get-Date) -lt $deadline) {
            Start-Sleep -Milliseconds 200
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
        if ($relayProc -and -not $relayProc.HasExited) {
            Stop-Process -Id $relayProc.Id -Force -ErrorAction SilentlyContinue
        }
    }

    $hostText = if (Test-Path $hostLog) { Get-Content $hostLog -Raw } else { '' }
    $clientText = if (Test-Path $clientLog) { Get-Content $clientLog -Raw } else { '' }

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
    if ($RelayPort -gt 0 -and ($hostSummary -notmatch 'relay=true' -or $clientSummary -notmatch 'relay=true')) {
        throw "Scenario '$Name' failed: relay=true not confirmed in summaries!"
    }
    if ($EmptyClientProfile) {
        if ($clientText -notmatch 'PvZ net applied host profile blobs') {
            throw "Scenario '$Name' failed: client did not apply host profile blobs!"
        }
        $clientSaveFiles = Get-ChildItem -LiteralPath $clientUser -Recurse -File -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^(game_0\.dat|63E83FF[DEF])$' }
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
    if ($compare.a.board_frames -le 0) {
        throw "Scenario '$Name' never reached Board (board_frames=$($compare.a.board_frames))!"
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
        peak_counts = $compare.a.peak_counts
        differing_frames = $compare.differing_frames
        host_summary = $hostSummary
        client_summary = $clientSummary
        dir = $dir
    }
}

$results = @()
if ($Scenario -eq 'all' -or $Scenario -eq 'coop') {
    $results += Invoke-LoopbackScenario -Name 'coop' -Port 27115 `
        -ReplayP1 'tests/replays/net_loopback_coop_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_coop_p2.csv' `
        -StateFrames 3600
}
if ($Scenario -eq 'all' -or $Scenario -eq 'versus') {
    $results += Invoke-LoopbackScenario -Name 'versus' -Port 27116 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 3600
}
if ($Scenario -eq 'all' -or $Scenario -eq 'dualmouse') {
    $results += Invoke-LoopbackScenario -Name 'dualmouse' -Port 27118 `
        -ReplayP1 'tests/replays/net_loopback_dualmouse_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_dualmouse_p2.csv' `
        -StateFrames 3600
}
if ($Scenario -eq 'all' -or $Scenario -eq 'diffprofile') {
    $results += Invoke-LoopbackScenario -Name 'diffprofile' -Port 27119 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 3600 -EmptyClientProfile $true -TestUnlock $true
}
if ($Scenario -eq 'all' -or $Scenario -eq 'relay') {
    $results += Invoke-LoopbackScenario -Name 'relay' -Port 27121 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 3600 -RelayPort 27120 -RelayRoom 'T38ROOM'
}
if ($Scenario -eq 'all' -or $Scenario -eq 'desync') {
    $results += Invoke-LoopbackScenario -Name 'desync_control' -Port 27117 `
        -ReplayP1 'tests/replays/net_loopback_vs_p1.csv' `
        -ReplayP2 'tests/replays/net_loopback_vs_p2.csv' `
        -StateFrames 3600 -HostMutateFrame 3000 -ExpectDesync $true
}

$reportPath = Join-Path $runRoot 'summary.json'
$results | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $reportPath -Encoding utf8
Write-Host "All requested loopback scenarios PASSED. Summary: $reportPath"
