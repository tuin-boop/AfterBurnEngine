param([int]$Frames=180)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $root 'build/verification'
$ini=Join-Path $root 'build/playable/TuinDukeEnhanced.ini'
$iniHash=(Get-FileHash $ini).Hash
$rows=@()
function Check-GameLoad {
 if(Get-CimInstance Win32_Process -Filter "Name LIKE 'FortniteClient%'"){throw 'Fortnite is running; hold performance measurements until it is closed.'}
}
$cases=@()
foreach($round in 0,1){
 $modes=if($round -eq 0){@(0,1,3)}else{@(3,1,0)}
 foreach($mode in $modes){$cases+=@{Scene='test2-moving';Save=1;Mode=$mode;Round=$round;Move=$true;Live=$true;Device=2}}
}
foreach($mode in 0,3){$cases+=@{Scene='test2-still';Save=1;Mode=$mode;Round=0;Move=$false;Live=$true;Device=2}}
foreach($mode in 0,3){$cases+=@{Scene='test-moving-gpu';Save=0;Mode=$mode;Round=0;Move=$true;Live=$false;Device=1}}
try {
 Check-GameLoad
 foreach($case in $cases){
  Check-GameLoad
  $env:TUINDUKE_TEST_GPU_LIGHTS=[string]$case.Device
  $env:TUINDUKE_TEST_WALL_BATCH=[string]$case.Mode
  $name="wall-timing-$($case.Scene)-$($case.Mode)-$($case.Round)"
  & $benchmark -Name $name -SaveSlot $case.Save -GPU -Frames $Frames -Width 2560 -Height 1440 -CompactHUD -TextureFilter -Move:$case.Move -Gameplay:$case.Live -Idle -Bloom 100 -RoomContrast 0 | Out-Null
  Check-GameLoad
  $data=@{}
  foreach($line in Get-Content (Join-Path $artifacts "$name-playable-smoke.txt")){if($line -match '^([a-z0-9_]+)=(.*)$'){$data[$matches[1]]=$matches[2]}}
  $rows+=[pscustomobject]@{Scene=$case.Scene;Mode=$case.Mode;Round=$case.Round;Frames=$data.profile_frames;Render_ms=$data.render_ms;Presentation_ms=$data.presentation_ms;Interval_ms=$data.frame_interval_ms;Artifact=$name}
  $rows|Export-Csv (Join-Path $artifacts 'wall-batch-timings.csv') -NoTypeInformation
  Write-Output "$name CPU=$($data.render_ms)ms frame=$($data.frame_interval_ms)ms"
 }
} finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_WALL_BATCH -ErrorAction SilentlyContinue
 if((Get-FileHash $ini).Hash -ne $iniHash){throw 'Wall benchmarks changed the user configuration'}
}
