$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $root 'build/verification'
$saves=@('game0.sav','game1.sav')|ForEach-Object {Join-Path $root "build/playable/$_"}
$before=@($saves|ForEach-Object {(Get-FileHash $_).Hash})
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0'
 foreach($moving in $false,$true){
  foreach($global in $true,$false){
   if($global){$env:TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY='1'}else{Remove-Item Env:TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY -ErrorAction SilentlyContinue}
   & $benchmark -Name "screen-geometry-$moving-$global" -SaveSlot 1 -GPU -Frames 24 -Width 1280 -Height 720 -CompactHUD -TextureFilter -Move:$moving -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  }
  foreach($file in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   if((Get-FileHash (Join-Path $artifacts "screen-geometry-$moving-True-$file")).Hash -ne (Get-FileHash (Join-Path $artifacts "screen-geometry-$moving-False-$file")).Hash){throw "Screen geometry comparison failed: moving=$moving $file"}
  }
  Write-Output "Global/local screen-cache images and sequences match: moving=$moving"
 }
 Remove-Item Env:TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY -ErrorAction SilentlyContinue
 $env:TUINDUKE_VERIFY_SCREEN_SAMPLES='1'
 & $benchmark -Name screen-geometry-live-audit -SaveSlot 1 -GPU -Frames 32 -Width 1280 -Height 720 -CompactHUD -TextureFilter -Bloom 100 -RoomContrast 0 -Gameplay -Idle | Out-Null
 $log=Get-Content (Join-Path $artifacts 'screen-geometry-live-audit-engine.log') -Raw
 if($log -notmatch 'audits=[1-9][0-9]* wall_local_hits=[1-9][0-9]* flat_local_hits=[1-9][0-9]*'){throw 'Live screen audit did not exercise retained wall and plane samples'}
 Write-Output 'Live TEST2 wall/plane RGB and shade cache-hit recalculations passed.'
 # Exercise both global and regional invalidation through the original sliding
 # door, with CPU/GPU RGB auditing and complete 96-frame sequence comparison.
 & (Join-Path $PSScriptRoot 'verify-saved-door.ps1') -Audit
 if(!$?){throw 'Saved door verification failed'}
} finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_GLOBAL_SCREEN_GEOMETRY,Env:TUINDUKE_VERIFY_SCREEN_SAMPLES -ErrorAction SilentlyContinue
 for($i=0;$i -lt $saves.Count;$i++){if((Get-FileHash $saves[$i]).Hash -ne $before[$i]){throw 'Screen-cache verification changed a save'}}
}
