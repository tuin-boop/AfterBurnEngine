param([int]$FieldMode=2,[switch]$Audit,[switch]$ReuseReference)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $root 'build/verification'
$protected=@("$root/build/playable/TuinDukeEnhanced.ini","$root/build/playable/game0.sav","$root/build/playable/game1.sav")
if(Test-Path "$root/build/playable/game2.sav"){$protected+="$root/build/playable/game2.sav"}
$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
$cases=@(
 @{Name='test2';SaveSlot=1;Frames=12;TextureFilter=$true},
 @{Name='test2-moving';SaveSlot=1;Frames=12;Move=$true;TextureFilter=$true},
 @{Name='test2-original';SaveSlot=1;Frames=12;Move=$true},
 @{Name='test-moving';SaveSlot=0;Frames=12;Move=$true;TextureFilter=$true},
 @{Name='roof';Fixture=100;Frames=4},
 @{Name='space';Episode=2;Level=1;SpawnView=$true;Frames=4},
 @{Name='security';Fixture=502;SecurityAudit=$true;Frames=4;TextureFilter=$true},
 @{Name='karaoke';Episode=3;Level=1;Fixture=1244;Frames=4},
 @{Name='door';SaveSlot=0;Frames=96;TextureFilter=$true}
)
if(Test-Path "$root/build/playable/game2.sav"){$cases+=@{Name='street-test3';SaveSlot=2;Frames=12;TextureFilter=$true}}
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0'
 $env:TUINDUKE_TEST_GPU_WORLD_FIELDS=[string]$FieldMode
 if($Audit){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}
 foreach($case in $cases){
  $argsForCase=$case.Clone();$name=$argsForCase.Name;$argsForCase.Remove('Name')
  if($name -eq 'door'){$env:TUINDUKE_SAVED_DOOR='1'}
  foreach($world in 0,1){
   if($world -eq 0 -and $ReuseReference -and (Test-Path (Join-Path $artifacts "world-quality-$name-0-frame-hashes.txt"))){continue}
   $env:TUINDUKE_TEST_GPU_WORLD=[string]$world
   & $benchmark @argsForCase -Name "world-quality-$name-$world" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  }
  foreach($file in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   if((Get-FileHash (Join-Path $artifacts "world-quality-$name-0-$file")).Hash -ne (Get-FileHash (Join-Path $artifacts "world-quality-$name-1-$file")).Hash){throw "GPU world mismatch: $name $file"}
  }
  $log=Get-Content (Join-Path $artifacts "world-quality-$name-1-engine.log") -Raw
  if($log -notmatch 'GPU world summary: views=[1-9][0-9]* draws=[1-9][0-9]* CPU_replays=0'){throw "GPU world did not draw cleanly: $name"}
  Write-Output "CPU/GPU world indexed/presented images and sequences match: $name"
  Remove-Item Env:TUINDUKE_SAVED_DOOR -ErrorAction SilentlyContinue
 }
 # Full scene runs above audit node math. Tiny forced chunks test image parity;
 # repeating CPU node audits per chunk adds artificial synchronization costs.
 Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES,Env:TUINDUKE_VERIFY_PACKED_READBACK -ErrorAction SilentlyContinue
 foreach($failure in 'TUINDUKE_TEST_GPU_WORLD_FAIL','TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL','TUINDUKE_TEST_WORLD_COMMAND_LIMIT'){
  $env:TUINDUKE_TEST_GPU_WORLD='1';Set-Item "Env:$failure" $(if($failure -eq 'TUINDUKE_TEST_WORLD_COMMAND_LIMIT'){'32'}else{'1'})
  & $benchmark -Name "world-quality-$failure" -SaveSlot 1 -Move -TextureFilter -GPU -Frames $(if($failure -eq 'TUINDUKE_TEST_WORLD_COMMAND_LIMIT'){4}else{12}) -Width 1280 -Height 720 -CompactHUD -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  Remove-Item "Env:$failure"
  $actual=@(Get-Content (Join-Path $artifacts "world-quality-$failure-frame-hashes.txt"));$expected=@(Get-Content (Join-Path $artifacts 'world-quality-test2-moving-0-frame-hashes.txt') -TotalCount $actual.Count)
  if(Compare-Object $actual $expected){throw "World fallback/flush mismatch: $failure"}
  Write-Output "Exact CPU image after world capability/dispatch/flush case: $failure"
 }
} finally {
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Verification changed protected file $p"}}
 Remove-Item Env:TUINDUKE_TEST_GPU_WORLD_FIELDS,Env:TUINDUKE_VERIFY_GPU_WORLD_NODES,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_GPU_WORLD_FAIL,Env:TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL,Env:TUINDUKE_TEST_WORLD_COMMAND_LIMIT,Env:TUINDUKE_SAVED_DOOR -ErrorAction SilentlyContinue
}
