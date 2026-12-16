param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variables='TUINDUKE_TEST_NIGHT','TUINDUKE_TEST_NIGHT_DARKNESS','TUINDUKE_NIGHT_AUDIT','TUINDUKE_VERIFY_GPU_WORLD_NODES','TUINDUKE_TEST_CAMERA'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_NIGHT_AUDIT='1'
 foreach($case in @('room-cpu','room-gpu','slope-cpu','slope-gpu','room-off','room-zero')){
  $device=if($case.EndsWith('cpu')){0}else{2}
  $env:TUINDUKE_TEST_NIGHT=if($case.EndsWith('off')){'0'}else{'1'}
  $env:TUINDUKE_TEST_NIGHT_DARKNESS=if($case.EndsWith('zero')){'0'}else{'75'}
  if($case.StartsWith('slope')){$env:TUINDUKE_TEST_CAMERA='10500,51000,-1652,1024,100'}else{Remove-Item Env:TUINDUKE_TEST_CAMERA -ErrorAction SilentlyContinue}
  if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $name="night-interior-$case"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot 0 -GPU -WorldRenderer $device -WorldFields $device -Frames 4 -FrameHashes -Width 960 -Height 540 -Monsters 1 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  $audit=Get-Content (Join-Path $runtime 'night-lighting-check.txt') -Raw
  Copy-Item (Join-Path $runtime 'night-lighting-check.txt') (Join-Path $taskRoot "build/verification/$name-audit.txt") -Force
  if($audit -notmatch 'errors=0' -or $audit -notmatch 'window_lit_sectors=[1-9]'){throw "Native room classification failed: $case"}
  Write-Output "Passed $case"
 }
 foreach($pair in @(@('room-cpu','room-gpu'),@('slope-cpu','slope-gpu'),@('room-off','room-zero'))){
  foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
   if((Get-FileHash (Join-Path $taskRoot "build/verification/night-interior-$($pair[0])-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/night-interior-$($pair[1])-$file")).Hash){throw "Image mismatch: $pair $file"}
  }
 }
 Write-Output 'Room and slope CPU/GPU captures and frame hashes match; OFF/0% match.'
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
