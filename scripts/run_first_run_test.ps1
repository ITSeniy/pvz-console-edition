[CmdletBinding()]
param(
    [string]$BuildDirectory = 'build',
    [string]$Package = 'Plants vs. Zombies (World) (XBLA)/584109FF/000D0000/281104A67F7C961E2736A5F6F524D43FC81EB79158',
    [string]$Disc = 'Plants vs. Zombies (USA) (En,Ja,Fr,De,Es,It).iso'
)
$ErrorActionPreference = 'Stop'
$repo = Split-Path $PSScriptRoot -Parent
$exe = Join-Path (Join-Path $repo $BuildDirectory) 'pvz-console-edition.exe'
$root = Join-Path $repo ("runtime-data/first-run/" + [guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root | Out-Null
Write-Host "First-run logs in $root"
Set-Content -LiteralPath "$root/title.csv" -Encoding ASCII -Value '0,400,300,wait_title'

function Invoke-FirstRunCase([string]$Name, [string]$Source, [string]$Answer, [string]$Expected,
                             [string]$Edition = '', [switch]$CloseDuringImport) {
    $log = "$root/$Name.log"
    $arguments = @("--game_data_root=$root/game", "--user_data_root=$root/user", "--cache_root=$root/cache",
        "--log_file=$log", '--log_flush_interval=1', '--pvz_input_trace=true', '--pvz_pause_on_focus_loss=false',
        '--pvz_skip_intro=true', '--pvz_mouse_cursor=true', "--pvz_input_replay=$root/title.csv", "--pvz_unlock_package=$Source", "--pvz_import_answer=$Answer")
    $process = Start-Process -FilePath $exe -WorkingDirectory $repo -WindowStyle Hidden -PassThru `
        -ArgumentList ($arguments | ForEach-Object { '"' + $_ + '"' })
    try {
        $limit = (Get-Date).AddSeconds(45)
        do {
            Start-Sleep -Milliseconds 25
            $text = if (Test-Path -LiteralPath $log) { Get-Content -Raw -LiteralPath $log } else { '' }
            if ($process.HasExited) { break }
            if (($Edition -and $text -match 'PvZ replay wait_title ready') -or
                ($CloseDuringImport -and $text -match $Expected)) {
                if (!$process.CloseMainWindow()) { throw "Cannot close $Name" }
                break
            }
        } while ((Get-Date) -lt $limit)
        if (!$process.WaitForExit(6000) -or $process.ExitCode -ne 0) { throw "Exit failed in $Name" }
    } finally {
        if (!$process.HasExited) { $process.Kill(); $process.WaitForExit() }
    }
    $text = Get-Content -Raw -LiteralPath $log
    if ($text -notmatch $Expected -or $text -match '\[critical\]|Unhandled guest' -or
        ($Edition -and ($text -notmatch "PvZ edition: $Edition " -or $text -notmatch 'PvZ replay wait_title ready')) -or
        (!$Edition -and $text -match 'PvZ edition:')) { throw "Unexpected launch result in $log" }
    if (Get-ChildItem -LiteralPath $root -Recurse -Force -Filter '.pvz-stage-*') { throw "Left staging files in $Name" }
    Write-Host "PASS $Name"
}

Invoke-FirstRunCase invalid 'README.md' trial 'first-run import failed'
Invoke-FirstRunCase cancel $Package cancel 'first-run import cancelled'
if (Test-Path -LiteralPath "$root/game/default.xex") { throw 'Cancelled setup published the XEX' }
New-Item -ItemType Directory -Path "$root/game/.pvz-import.toml" | Out-Null
Invoke-FirstRunCase blocked $Package trial 'receipt cannot be written'
if (Test-Path -LiteralPath "$root/game/default.xex") { throw 'Failed receipt published the XEX' }
Remove-Item -LiteralPath "$root/game/.pvz-import.toml"
Invoke-FirstRunCase trial $Package trial 'first-run import: trial' trial
Invoke-FirstRunCase restart 'README.md' cancel 'PvZ edition: trial' trial
Set-Content -LiteralPath "$root/game/main.pak" -Value 'corrupt'
Invoke-FirstRunCase repair $Package full 'first-run import: full' full
Set-Content -LiteralPath "$root/game/default.xex" -Value 'corrupt'
Invoke-FirstRunCase closing $Package trial 'first-run import: installing' -CloseDuringImport
Invoke-FirstRunCase afterclose 'README.md' cancel 'PvZ edition: trial' trial
if ($Disc) {
    Set-Content -LiteralPath "$root/game/en.pak" -Value 'corrupt'
    Invoke-FirstRunCase disc $Disc trial 'first-run import: installing disc' full
    if (!(Select-String -Quiet -LiteralPath "$root/game/.pvz-import.toml" -Pattern 'source = "disc"')) {
        throw 'Missing disc provenance'
    }
}
