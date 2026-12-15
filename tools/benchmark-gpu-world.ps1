param([int]$Frames=180,[switch]$CompareStages,[switch]$Frozen,[switch]$ReversePair,[int]$SaveSlot=1,[switch]$Stationary)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$artifacts=Join-Path $root 'build/verification'
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$paths=@("$root/build/playable/TuinDukeEnhanced.ini","$root/build/playable/game0.sav","$root/build/playable/game1.sav")
if(Test-Path "$root/build/playable/game2.sav"){$paths+="$root/build/playable/game2.sav"}
$hashes=@{};foreach($p in $paths){$hashes[$p]=(Get-FileHash $p).Hash}
function Check-GameLoad {if(Get-CimInstance Win32_Process -Filter "Name LIKE 'FortniteClient%'"){throw 'Fortnite is running; hold performance measurements until it is closed.'}}
$cases=@(@{Name='cpu';World=0;Field=0},@{Name='gpu';World=1;Field=2})
if($CompareStages){$cases+=@{Name='gpu-raster';World=1;Field=0};$cases+=@{Name='gpu-interpolate';World=1;Field=1}}
if($ReversePair){$reverse=@($cases);[array]::Reverse($reverse);$cases+=$reverse}
$rows=@()
try {
 Check-GameLoad
 foreach($case in $cases){
  Check-GameLoad
  $env:TUINDUKE_TEST_GPU_WORLD=[string]$case.World
  $env:TUINDUKE_TEST_GPU_WORLD_FIELDS=[string]$case.Field
  $env:TUINDUKE_TEST_GPU_LIGHTS='2'
  Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue
  $motion=if($Stationary){'still'}else{'moving'}
  $name="world-timing-save$SaveSlot-$motion-$($rows.Count)-$($case.Name)"
  if($Frozen){$name="world-frozen-save$SaveSlot-$motion-$($rows.Count)-$($case.Name)"}
  & $benchmark -Name $name -SaveSlot $SaveSlot -GPU -Frames $Frames -Width 2560 -Height 1440 -CompactHUD -TextureFilter -Move:(!$Stationary) -Gameplay:(!$Frozen) -Idle -Bloom 100 -RoomContrast 0 | Out-Null
  Check-GameLoad
  $data=@{};foreach($line in Get-Content "$artifacts/$name-playable-smoke.txt"){if($line -match '^([a-z0-9_]+)=(.*)$'){$data[$matches[1]]=$matches[2]}}
  $rows+=[pscustomobject]@{Scene='test2-moving';Renderer=$case.Name;Frames=$data.profile_frames;Render_ms=$data.render_ms;Presentation_ms=$data.presentation_ms;Interval_ms=$data.frame_interval_ms;Artifact=$name}
  $csv=if($Frozen){"gpu-world-frozen-save$SaveSlot-$motion-timings.csv"}else{"gpu-world-save$SaveSlot-$motion-timings.csv"}
  $rows|Export-Csv "$artifacts/$csv"
  Write-Output "$name render=$($data.render_ms)ms frame=$($data.frame_interval_ms)ms"
 }
} finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_WORLD_FIELDS,Env:TUINDUKE_TEST_GPU_LIGHTS -ErrorAction SilentlyContinue
 foreach($p in $paths){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Benchmark changed protected file $p"}}
}
