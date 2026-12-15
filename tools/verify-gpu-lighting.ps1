param([switch]$Quick)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path $taskRoot 'build/verification'
$save=Join-Path $taskRoot 'build/playable/game0.sav'
$saveHash=(Get-FileHash $save).Hash
$cases=@(
 @{Name='saved-moving';SaveSlot=0;Move=$true;Frames=15},
 @{Name='saved-art';SaveSlot=0;Move=$true;Frames=15;TextureFilter=$true},
 @{Name='test2';SaveSlot=1;Frames=12;TextureFilter=$true},
 @{Name='test2-moving';SaveSlot=1;Move=$true;Frames=12;TextureFilter=$true},
 @{Name='roof';Fixture=100;Frames=4},
 @{Name='space';Episode=2;Level=1;SpawnView=$true;Frames=4},
 @{Name='doors';Episode=1;Level=2;Scene='bookstore';Fixture=701;Door=$true;Frames=20},
 @{Name='security';Fixture=502;SecurityAudit=$true;Frames=4},
 @{Name='karaoke';Episode=3;Level=1;Fixture=1244;Frames=4}
)
if($Quick){$cases=$cases[0..1]}
try {
 foreach($case in $cases){
  $base=$case.Name;$caseArgs=$case.Clone();$caseArgs.Remove('Name')
  foreach($device in 0,1){
   $env:TUINDUKE_TEST_GPU_LIGHTS=[string]$device
   if($device){$env:TUINDUKE_VERIFY_GPU_LIGHTS='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_LIGHTS -ErrorAction SilentlyContinue}
   & $benchmark @caseArgs -Name "gpu-quality-$base-$device" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 0 -RoomContrast 0 | Out-Null
  }
  $old=(Get-FileHash (Join-Path $artifacts "gpu-quality-$base-0-original-engine-frame.bmp")).Hash
  $new=(Get-FileHash (Join-Path $artifacts "gpu-quality-$base-1-original-engine-frame.bmp")).Hash
  if($old -ne $new){throw "CPU/GPU indexed image mismatch: $base"}
  Write-Output "CPU/GPU raw image parity and RGB audit passed: $base"
 }
 Remove-Item Env:TUINDUKE_VERIFY_GPU_LIGHTS -ErrorAction SilentlyContinue
 foreach($failure in 'TUINDUKE_TEST_GPU_LIGHT_FAIL','TUINDUKE_TEST_GPU_DISPATCH_FAIL'){
  $env:TUINDUKE_TEST_GPU_LIGHTS='1';Set-Item "Env:$failure" '1'
  & $benchmark -SaveSlot 0 -Move -Frames 15 -Name "gpu-quality-$failure" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 0 -RoomContrast 0 | Out-Null
  Remove-Item "Env:$failure"
  if((Get-FileHash (Join-Path $artifacts "gpu-quality-$failure-original-engine-frame.bmp")).Hash -ne (Get-FileHash (Join-Path $artifacts 'gpu-quality-saved-moving-0-original-engine-frame.bmp')).Hash){throw "Exact CPU fallback failed: $failure"}
  Write-Output "Exact CPU image fallback passed: $failure"
 }
}finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_VERIFY_GPU_LIGHTS,Env:TUINDUKE_TEST_GPU_LIGHT_FAIL,Env:TUINDUKE_TEST_GPU_DISPATCH_FAIL -ErrorAction SilentlyContinue
 if((Get-FileHash $save).Hash -ne $saveHash){throw 'Original save changed'}
}
