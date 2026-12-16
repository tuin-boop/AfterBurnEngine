param([string]$RuntimeDirectory='build/benchmark-runtime',[ValidateRange(0,9)][int]$SaveSlot=0)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variable='TUINDUKE_VERIFY_GPU_WORLD_NODES';$saved=[Environment]::GetEnvironmentVariable($variable,'Process')
$skySaved=[Environment]::GetEnvironmentVariable('TUINDUKE_TEST_LEGACY_SKY_LIGHTING','Process')
$referenceSaved=[Environment]::GetEnvironmentVariable('TUINDUKE_TEST_CPU_OPAQUE_REFERENCE','Process')
$weaponSaved=[Environment]::GetEnvironmentVariable('TUINDUKE_TEST_STABLE_WEAPON','Process')
try {
 # Preserve the original dense sky sample pattern as a deliberate cache stress
 # case even though ordinary sky rendering now correctly skips wall lighting.
 $env:TUINDUKE_TEST_LEGACY_SKY_LIGHTING='1'
 $env:TUINDUKE_TEST_CPU_OPAQUE_REFERENCE='1';$env:TUINDUKE_TEST_STABLE_WEAPON='1'
 foreach($moving in $false,$true){
  $view=if($moving){'moving'}else{'fixed'}
  foreach($device in 0,2){
   if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
   $name="node-collision-$view-$device"
   & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot $SaveSlot -GPU -WorldRenderer $device -WorldFields $device -Move:$moving -Width 2560 -Height 1440 -Frames $(if($moving){16}else{48}) -FrameHashes -Monsters 0 -Voxels -CompactHUD -Weapon 1 -Bloom 100 -RoomContrast 8 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
   if($device){
    $log=Get-Content (Join-Path $taskRoot "build/verification/$name-engine.log") -Raw
    if($log -match 'requires original CPU replay' -or $log -notmatch 'CPU_replays=0'){throw "Unexpected CPU replay in $view view"}
    if(!$moving -and $log -notmatch 'node_hash_collisions=[1-9]'){throw 'This save did not exercise a node hash collision'}
   }
  }
  foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
   if((Get-FileHash (Join-Path $taskRoot "build/verification/node-collision-$view-0-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/node-collision-$view-2-$file")).Hash){throw "CPU/GPU mismatch in $view view: $file"}
  }
  Write-Output "Passed $view view: exact CPU/GPU captures and hashes, no CPU replays."
 }
} finally {
 if($null -eq $saved){Remove-Item "Env:$variable" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($variable,$saved,'Process')}
 if($null -eq $skySaved){Remove-Item Env:TUINDUKE_TEST_LEGACY_SKY_LIGHTING -ErrorAction SilentlyContinue}else{$env:TUINDUKE_TEST_LEGACY_SKY_LIGHTING=$skySaved}
 if($null -eq $referenceSaved){Remove-Item Env:TUINDUKE_TEST_CPU_OPAQUE_REFERENCE -ErrorAction SilentlyContinue}else{$env:TUINDUKE_TEST_CPU_OPAQUE_REFERENCE=$referenceSaved}
 if($null -eq $weaponSaved){Remove-Item Env:TUINDUKE_TEST_STABLE_WEAPON -ErrorAction SilentlyContinue}else{$env:TUINDUKE_TEST_STABLE_WEAPON=$weaponSaved}
}
