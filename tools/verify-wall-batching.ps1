$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $root 'build/verification'
$saves=@('game0.sav','game1.sav')|ForEach-Object {Join-Path $root "build/playable/$_"}
$before=@($saves|ForEach-Object {(Get-FileHash $_).Hash})
$cases=@(
 @{Name='test2-original';SaveSlot=1;Move=$true;Frames=24},
 @{Name='test2-hq4x';SaveSlot=1;Move=$true;Frames=24;TextureFilter=$true},
 @{Name='test-original';SaveSlot=0;Move=$true;Frames=24},
 @{Name='test-hq4x';SaveSlot=0;Move=$true;Frames=24;TextureFilter=$true},
 @{Name='roof';Fixture=100;Frames=4},
 @{Name='space';Episode=2;Level=1;SpawnView=$true;Frames=4},
 @{Name='security';Fixture=502;SecurityAudit=$true;Frames=4;TextureFilter=$true}
)
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0'
 foreach($case in $cases){
  $argsForCase=$case.Clone();$name=$argsForCase.Name;$argsForCase.Remove('Name')
  foreach($mode in 0,3){
   $env:TUINDUKE_TEST_WALL_BATCH=[string]$mode
   & $benchmark @argsForCase -Name "wall-batch-$name-$mode" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  }
  foreach($file in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   if((Get-FileHash (Join-Path $artifacts "wall-batch-$name-0-$file")).Hash -ne (Get-FileHash (Join-Path $artifacts "wall-batch-$name-3-$file")).Hash){throw "Wall batching mismatch: $name $file"}
  }
  Write-Output "Scalar/batched indexed and presented image parity: $name"
 }
 $log=Get-Content (Join-Path $artifacts 'wall-batch-test2-hq4x-3-engine.log') -Raw
 if($log -notmatch 'staged_columns=[1-9][0-9]*'){throw 'TEST2 did not exercise staged columns'}
 foreach($mode in 0,3){
  $env:TUINDUKE_TEST_WALL_BATCH=[string]$mode
  $env:TUINDUKE_SAVED_DOOR='1'
  & $benchmark -Name "wall-batch-door-$mode" -SaveSlot 0 -GPU -Frames 96 -Width 1280 -Height 720 -CompactHUD -TextureFilter -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
 }
 if((Get-FileHash (Join-Path $artifacts 'wall-batch-door-0-frame-hashes.txt')).Hash -ne (Get-FileHash (Join-Path $artifacts 'wall-batch-door-3-frame-hashes.txt')).Hash){throw 'Wall batching changed the animated door frames'}
 Write-Output 'All 96 animated door frames match with wall batching.'
} finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_WALL_BATCH,Env:TUINDUKE_SAVED_DOOR -ErrorAction SilentlyContinue
 for($i=0;$i -lt $saves.Count;$i++){if((Get-FileHash $saves[$i]).Hash -ne $before[$i]){throw 'Wall batching verification changed a save'}}
}
