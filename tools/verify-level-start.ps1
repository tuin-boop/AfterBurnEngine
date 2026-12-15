$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$artifacts=Join-Path $taskRoot 'build/verification'
foreach($art in $false,$true){
    $name=if($art){'e2l1-menu-fixed-on'}else{'e2l1-menu-fixed-off'}
    & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -Episode 2 -Level 1 -SpawnView -MenuVoice -Gameplay -GPU -Frames 180 -Width 2560 -Height 1440 -CompactHUD -TextureFilter:$art | Out-Null
    $log=Get-Content (Join-Path $artifacts "$name-engine.log") -Raw
    $report=Get-Content (Join-Path $artifacts "$name-playable-smoke.txt") -Raw
    if($log -notmatch 'Menu skill voice started: sound=107 lock=200' -or $log -notmatch 'Level ready: episode=2 level=1'){throw 'Original menu voice did not complete before E2L1 entry'}
    if($report -notmatch 'episode=2\r?\nlevel=1' -or $report -notmatch 'control_updates=[1-9]'){throw 'Episode 2 gameplay did not run'}
    Write-Output "E2L1 menu voice, level entry and gameplay passed; source HQ4x=$art."
}
& (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name e1l1-menu-fixed -Episode 1 -Level 1 -SpawnView -MenuVoice -GPU -Frames 8 -Width 1280 -Height 720 -CompactHUD -TextureFilter | Out-Null
if((Get-Content (Join-Path $artifacts 'e1l1-menu-fixed-engine.log') -Raw) -notmatch 'Level ready: episode=1 level=1'){throw 'Episode 1 menu entry regression'}
Write-Output 'Episode 1 menu voice and level entry passed.'
foreach($art in $false,$true){
    $name=if($art){'e2l1-real-menu-on'}else{'e2l1-real-menu-off'}
    & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -Episode 1 -Level 1 -SpawnView -EpisodeMenu -Gameplay -GPU -Frames 180 -Width 2560 -Height 1440 -CompactHUD -TextureFilter:$art | Out-Null
    if((Get-Content (Join-Path $artifacts "$name-episode-menu-check.txt") -Raw) -notmatch 'errors=0'){throw 'Original episode/skill menu failed'}
    if((Get-Content (Join-Path $artifacts "$name-engine.log") -Raw) -notmatch 'Episode menu test: entered E2L1'){throw 'Original episode menu never entered E2L1'}
    Write-Output "Original E1-to-E2 menu transition passed; source HQ4x=$art."
}
