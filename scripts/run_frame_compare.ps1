<# T22: capture two configurations on identical recorded logical steps, then
compare exact pixels/bytes. Inputs and processes are isolated and SHA-pinned.
No new replay is recorded; no frames are written outside the new output root.
#>
[CmdletBinding()]
param(
    [ValidateSet('adventure','versus','minigame','zen','menu','laststand','quarium')]
    [string[]]$Cases=@('adventure','versus','minigame','zen','menu'),
    [string]$Baseline='runtime-data/zen-shop-probe-user',
    [string]$ReplayDirectory='tests/replays/native-proof',
    [string]$OutputRoot,
    [string[]]$LeftArgs=@(),
    [string[]]$RightArgs=@(),
    [switch]$AcceptedPackages,
    [switch]$InjectError,
    [switch]$Shadow,
    [switch]$ShadowInjectError,
    [ValidateRange(1,1000)][int]$FrameCount=20,
    [string]$Steps,
    [ValidateRange(30,7200)][int]$TimeoutSeconds=1800
)
$ErrorActionPreference='Stop'
Set-Location (Split-Path $PSScriptRoot -Parent)
$root=(Get-Location).Path
function Hash([string]$Path) { (Get-FileHash -LiteralPath $Path -Algorithm SHA256).Hash.ToLowerInvariant() }
function File-Hashes([string]$Directory) {
    $result=[ordered]@{}
    foreach($file in Get-ChildItem -LiteralPath $Directory -File -Recurse | Sort-Object FullName) {
        $result[[IO.Path]::GetRelativePath($Directory,$file.FullName).Replace('\','/')]=Hash $file.FullName
    }
    return $result
}
if(-not (Test-Path -LiteralPath $Baseline)) {
    $common=(& git rev-parse --git-common-dir).Trim()
    $candidate=Join-Path (Split-Path ([IO.Path]::GetFullPath($common)) -Parent) 'runtime-data/zen-shop-probe-user'
    if(Test-Path -LiteralPath $candidate) { $Baseline=$candidate }
}
$Baseline=(Resolve-Path -LiteralPath $Baseline).Path
$ReplayDirectory=(Resolve-Path -LiteralPath $ReplayDirectory).Path
$exe=(Resolve-Path -LiteralPath 'build/pvz-console-edition.exe').Path
if(-not $OutputRoot) { $OutputRoot=Join-Path $root ('runtime-data/t22/compare-'+(Get-Date -Format 'yyyyMMdd-HHmmss-fff')) }
$OutputRoot=[IO.Path]::GetFullPath($OutputRoot)
if(Test-Path -LiteralPath $OutputRoot) { throw 'OutputRoot must be new; earlier evidence is preserved.' }
New-Item -ItemType Directory -Path $OutputRoot | Out-Null
$packages=@('b001','b002','b003','b005','b008','b009','b010','b013','b014','b017','b018','b020','b028','b036','b037','b038','b040')
if($AcceptedPackages) { $RightArgs+=@($packages|ForEach-Object {"--pvz_native_$_=true"}) }
if($InjectError) { $RightArgs+=@('--pvz_native_widget_82473730=true','--pvz_native_widget_82473730_inject_error=true') }
$selectedPackages=@()
if($AcceptedPackages) { $selectedPackages=@($packages) }
foreach($argument in @($LeftArgs)+@($RightArgs)) {
    if($argument -match '^--(?:pvz_capture_steps|pvz_capture_step_directory|pvz_input_replay|pvz_replay_frame_locked|game_data_root|user_data_root|cache_root|log_file|pvz_render_scale)=') {
        throw "Reserved runner argument: $argument"
    }
}
$inputs=[ordered]@{ executable_sha256=(Hash $exe); game_lock_sha256=(Hash 'config/game.lock.json');
    runner_sha256=(Hash $PSCommandPath); comparator_sha256=(Hash 'scripts/compare_frames.py');
    assets=(File-Hashes (Join-Path $root 'assets'));
    baseline=(File-Hashes $Baseline); sources=[ordered]@{}; dlls=[ordered]@{} }
foreach($path in @('src/frame_capture.cpp','src/deterministic_replay.cpp','src/native/render_trace.cpp','src/native/render_trace.h','CMakeLists.txt')+
    @(Get-ChildItem src/native -Filter 'b0??_*.cpp' -File|ForEach-Object {$_.FullName})) {
    $inputs.sources[$path]=Hash $path
}
foreach($file in Get-ChildItem build -Filter '*.dll' -File) { $inputs.dlls[$file.Name]=Hash $file.FullName }
$summary=[ordered]@{schema=1;inputs=$inputs;accepted_packages=@($selectedPackages);
    left_args=@($LeftArgs);right_args=@($RightArgs);injected=[bool]$InjectError;cases=[ordered]@{};passed=$false}
function Save-Summary { $summary|ConvertTo-Json -Depth 35|Set-Content -LiteralPath (Join-Path $OutputRoot 'summary.json') -Encoding utf8 }
function Capture-Run([string]$Name,[string]$Side,[string]$Replay,[uint64[]]$Plan,[bool]$RequireReplayEnd,[string[]]$Extra) {
    $dir=Join-Path $OutputRoot "$Name/$Side"
    New-Item -ItemType Directory -Path $dir | Out-Null
    $user=Join-Path $dir 'user'
    if($Name -eq 'adventure') {
        New-Item -ItemType Directory -Path $user | Out-Null
        Copy-Item -LiteralPath 'build/pc_defaults.toml' -Destination (Join-Path $user 'pvz.toml')
    } else { Copy-Item -LiteralPath $Baseline -Destination $user -Recurse }
    $before=File-Hashes $user
    $frames=Join-Path $dir 'frames';$log=Join-Path $dir 'game.log'
    $arguments=@("--game_data_root=$root/assets","--user_data_root=$user","--cache_root=$dir/cache",
        "--log_file=$log",'--log_flush_interval=1','--log_max_size_mb=0','--fullscreen=false',
        '--pvz_skip_intro=true','--pvz_render_scale=1','--pvz_mouse_cursor=true','--pvz_input_trace=true',
        '--pvz_test_unlock=true','--pvz_replay_controller=true','--pvz_vsync=false','--pvz_pause_on_focus_loss=false',
        "--pvz_cursor_mode=$(if($Name -eq 'minigame'){'console'}else{'pc'})",'--pvz_controller_glyphs=xbox',
        '--pvz_deterministic_seed=42','--pvz_deterministic_clock=1792195200','--pvz_replay_frame_locked=true',
        "--pvz_input_replay=$Replay","--pvz_capture_steps=$($Plan -join ',')","--pvz_capture_step_directory=$frames")+@($Extra|Where-Object {$_})
    $receipt=[ordered]@{executable=$exe;arguments=@($arguments);input_profile=$before;complete=$false}
    $receipt|ConvertTo-Json -Depth 15|Set-Content -LiteralPath (Join-Path $dir 'run.json') -Encoding utf8
    $start=[Diagnostics.ProcessStartInfo]::new($exe)
    $start.WorkingDirectory=$root;$start.UseShellExecute=$false;$start.CreateNoWindow=$true
    $start.WindowStyle=[Diagnostics.ProcessWindowStyle]::Hidden
    foreach($argument in $arguments) { $start.ArgumentList.Add($argument) }
    $process=[Diagnostics.Process]::Start($start)
    $watch=[Diagnostics.Stopwatch]::StartNew()
    $complete=$false
    try {
        while($watch.Elapsed.TotalSeconds -lt $TimeoutSeconds) {
            $manifest=Join-Path $frames 'manifest.jsonl'
            if(Test-Path -LiteralPath $manifest) {
                $tail=Get-Content -LiteralPath $manifest -Tail 1 -ErrorAction SilentlyContinue
                if($tail -match '"record":"complete"') { $complete=$true;break }
            }
            if($process.HasExited) { break }
            Start-Sleep -Milliseconds 200
        }
    } finally {
        if(-not $process.HasExited) { $process.Kill();$process.WaitForExit() }
    }
    $receipt.complete=$complete;$receipt['elapsed_seconds']=$watch.Elapsed.TotalSeconds
    if(Test-Path -LiteralPath $log) { $receipt['log_sha256']=Hash $log }
    if(Test-Path -LiteralPath (Join-Path $frames 'manifest.jsonl')) { $receipt['capture_manifest_sha256']=Hash (Join-Path $frames 'manifest.jsonl') }
    $receipt|ConvertTo-Json -Depth 15|Set-Content -LiteralPath (Join-Path $dir 'run.json') -Encoding utf8
    if(-not $complete) { throw "Incomplete step capture: $Name/$Side; see $log" }
    if((Hash $exe) -ne $inputs.executable_sha256) { throw 'EXE changed while capturing.' }
    $text=Get-Content -LiteralPath $log -Raw
    if($text -match '(?im)\b(?:fatal|unhandled exception|device lost)\b') { throw "Runtime failure in $log" }
    if($RequireReplayEnd -and $text -notmatch 'PvZ frame replay completed ') { throw "Replay did not finish: $log" }
    return $receipt
}
foreach($name in $Cases) {
    $replay=Join-Path $ReplayDirectory "$name.csv"
    if(-not (Test-Path -LiteralPath $replay) -and $name -eq 'laststand') {
        $replay=Join-Path $root 'tests/replays/regression-steps/feedback_laststand_pc.steps.csv'
    }
    $lines=@(Get-Content -LiteralPath $replay)
    if($lines[0] -ne '# pvz-frame-locked-v1') { throw "Pre-existing frame-locked replay required: $replay" }
    $rows=@($lines|Where-Object {$_ -and -not $_.StartsWith('#')})
    $first=[uint64](($rows|Where-Object {$_.EndsWith(',wait_title')}|Select-Object -First 1).Split(',')[0])
    $lastRow=[uint64]($rows[-1].Split(',')[0])
    $last=$lastRow+100
    if($Steps) { $plan=@($Steps.Split(',')|ForEach-Object {[uint64]$_}|Sort-Object -Unique) }
    elseif($FrameCount -eq 1) { $plan=@($last) }
    else { $plan=@(0..($FrameCount-1)|ForEach-Object {[uint64]($first+20+[Math]::Floor(($last-$first-20)*$_/($FrameCount-1)))}) }
    if($plan.Count -ne $(if($Steps){$Steps.Split(',').Count}else{$FrameCount}) -or $plan[0] -le 0) { throw 'Capture plan contains duplicate or invalid steps.' }
    $case=[ordered]@{replay=$replay;replay_sha256=(Hash $replay);steps=$plan;runs=[ordered]@{};equal=$false}
    if(Test-Path -LiteralPath ($replay+'.json')) { $case['replay_provenance_sha256']=Hash ($replay+'.json') }
    $summary.cases[$name]=$case;Save-Summary
    if($Shadow) {
        $shadowArgs=@('--pvz_native_render_shadow=true')+@($RightArgs)
        if($ShadowInjectError) { $shadowArgs+=@('--pvz_native_render_inject_error=true') }
        $case.runs['shadow']=Capture-Run $name 'shadow' $replay $plan ($plan[-1] -gt $lastRow) $shadowArgs
        Save-Summary
        $left=Join-Path $OutputRoot "$name/shadow/frames"
        $right=Join-Path $OutputRoot "$name/shadow/frames-shadow"
    } else {
        foreach($side in @('left','right')) {
            $extra=if($side -eq 'left'){@($LeftArgs)}else{@($RightArgs)}
            $case.runs[$side]=Capture-Run $name $side $replay $plan ($plan[-1] -gt $lastRow) $extra
            Save-Summary
        }
        $left=Join-Path $OutputRoot "$name/left/frames";$right=Join-Path $OutputRoot "$name/right/frames"
    }
    if((Hash $replay) -ne $case.replay_sha256) { throw "Replay changed while capturing: $replay" }
    $diff=Join-Path $OutputRoot "$name/diff"
    & python -I scripts/compare_frames.py $left $right --output $diff --require-manifest
    $comparisonExit=$LASTEXITCODE
    if($comparisonExit -notin @(0,1)) { throw "Invalid frame evidence: $name" }
    $comparison=Get-Content -LiteralPath (Join-Path $diff 'report.json') -Raw|ConvertFrom-Json
    $case.equal=[bool]$comparison.equal;$case['comparison_sha256']=Hash (Join-Path $diff 'report.json')
    $case['first_differing_step']=$comparison.first_differing_step
    Save-Summary
    Write-Host "T22 $name equal=$($case.equal) first_difference=$($case.first_differing_step)"
}
$summary.passed=@($summary.cases.Values|Where-Object {-not $_.equal}).Count -eq 0
foreach($name in $inputs.assets.Keys) {
    if((Hash (Join-Path 'assets' $name)) -ne $inputs.assets[$name]) { throw "Game asset changed while capturing: $name" }
}
Save-Summary
# Hash-only reference, never an image. Profiles/arguments/source hashes are
# retained in summary.json and tied to each row by its SHA-256.
$manifestHash=Hash (Join-Path $OutputRoot 'summary.json')
$references=foreach($name in $summary.cases.Keys) {
    $dir=if($Shadow){Join-Path $OutputRoot "$name/shadow/frames"}else{Join-Path $OutputRoot "$name/left/frames"}
    foreach($file in Get-ChildItem -LiteralPath $dir -Filter 'step-*.ppm' -File|Sort-Object Name) {
        [pscustomobject]@{scenario=$name;step=[uint64]($file.BaseName.Substring(5));frame_sha256=(Hash $file.FullName);
            executable_sha256=$inputs.executable_sha256;replay_sha256=$summary.cases[$name].replay_sha256;
            xex_sha256=$inputs.assets['default.xex'];main_pak_sha256=$inputs.assets['main.pak'];en_pak_sha256=$inputs.assets['en.pak'];
            input_manifest_sha256=$manifestHash}
    }
}
$references|Export-Csv -LiteralPath (Join-Path $OutputRoot 'reference-hashes.csv') -NoTypeInformation -Encoding utf8
if(-not $summary.passed) { exit 1 }
