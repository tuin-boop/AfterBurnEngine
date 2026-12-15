param([switch]$Audit)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $taskRoot 'build/verification'
$save=Join-Path $taskRoot 'build/playable/game0.sav'
$saveHash=(Get-FileHash $save).Hash
$hashes=@()
try {
 $env:TUINDUKE_SAVED_DOOR='1'
 foreach($device in 0,1){
  $env:TUINDUKE_TEST_GPU_LIGHTS=[string]$device
  if($Audit -and $device){$env:TUINDUKE_VERIFY_GPU_LIGHTS='1'}
  foreach($scope in 'global','regional'){
   if($scope -eq 'global'){$env:TUINDUKE_TEST_GLOBAL_INVALIDATION='1'}else{Remove-Item Env:TUINDUKE_TEST_GLOBAL_INVALIDATION -ErrorAction SilentlyContinue}
   $name="door-regression-$device-$scope"
   & $benchmark -Name $name -SaveSlot 0 -GPU -Frames 96 -Width 1280 -Height 720 -CompactHUD -Bloom 0 -RoomContrast 0 -FrameHashes | Out-Null
   $hashes+=(Get-FileHash (Join-Path $artifacts "$name-frame-hashes.txt")).Hash
   $log=Get-Content (Join-Path $artifacts "$name-engine.log") -Raw
   if($log -notmatch 'Saved door sector=193 tag=16393'){throw 'Expected TEST sliding door was not selected'}
   if($scope -eq 'regional' -and $log -notmatch 'retained=[1-9]'){throw 'Regional invalidation retained no entries'}
   Write-Output "96 door-cycle frames checked: device=$device invalidation=$scope"
  }
 }
 if(@($hashes|Select-Object -Unique).Count -ne 1){throw 'CPU/GPU/global/regional animated door frames differ'}
 Write-Output 'All four animated door sequences match exactly.'
}finally {
 Remove-Item Env:TUINDUKE_SAVED_DOOR,Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_GLOBAL_INVALIDATION,Env:TUINDUKE_VERIFY_GPU_LIGHTS -ErrorAction SilentlyContinue
 if((Get-FileHash $save).Hash -ne $saveHash){throw 'Original TEST save changed'}
}
