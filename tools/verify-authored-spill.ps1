param([string]$RuntimeDirectory='build/benchmark-runtime',[ValidateRange(0,9)][int]$SaveSlot=0)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variables='TUINDUKE_AUTHORED_LIGHT_AUDIT','TUINDUKE_VERIFY_GPU_WORLD_NODES','TUINDUKE_VERIFY_VISIBILITY_CACHE'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_AUTHORED_LIGHT_AUDIT='1'
 $env:TUINDUKE_VERIFY_VISIBILITY_CACHE='1'
 foreach($device in 0,2){
  if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $name="authored-spill-$device"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot $SaveSlot -GPU -WorldRenderer $device -WorldFields $(if($device){2}else{0}) -Frames 4 -FrameHashes -Width 1280 -Height 720 -Monsters 1 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  $report=Join-Path $taskRoot "build/verification/$name-check.txt"
  Copy-Item (Join-Path $runtime 'authored-light-check.txt') $report -Force
  if((Get-Content $report -Raw) -notmatch 'errors=0'){throw "Authored spill failed on renderer $device"}
  Write-Output "Passed material, painted-shadow, room-distance and window/closed-portal checks on renderer $device"
 }
 foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt','check.txt'){
  if((Get-FileHash (Join-Path $taskRoot "build/verification/authored-spill-0-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/authored-spill-2-$file")).Hash){throw "Authored spill CPU/GPU mismatch: $file"}
 }
 Write-Output 'CPU/GPU images, frame hashes and native checks match.'
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
