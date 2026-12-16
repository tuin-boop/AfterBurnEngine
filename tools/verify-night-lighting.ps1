param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variables='TUINDUKE_TEST_NIGHT','TUINDUKE_TEST_NIGHT_DARKNESS','TUINDUKE_NIGHT_AUDIT','TUINDUKE_VERIFY_GPU_WORLD_NODES'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_NIGHT_AUDIT='1'
 foreach($case in @('e1-on','e1-off','e1-zero','e1-cpu','e3-on','e3-off','e2-on','e2-off')){
  $episode=if($case.StartsWith('e3')){3}elseif($case.StartsWith('e2')){2}else{1}
  $device=if($case.EndsWith('cpu')){0}else{2}
  $env:TUINDUKE_TEST_NIGHT=if($case.EndsWith('off')){'0'}else{'1'}
  $env:TUINDUKE_TEST_NIGHT_DARKNESS=if($case.EndsWith('zero')){'0'}else{'75'}
  if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $opts=@{Episode=$episode;Level=1;SpawnView=$true}
  if($episode -eq 1){$opts=@{SaveSlot=2}}
  $name="night-$case"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') @opts -Name $name -RuntimeDirectory $runtime -GPU -WorldRenderer $device -WorldFields $device -Frames 4 -FrameHashes -Width 960 -Height 540 -Monsters 1 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  $audit=Get-Content (Join-Path $runtime 'night-lighting-check.txt') -Raw
  Copy-Item (Join-Path $runtime 'night-lighting-check.txt') (Join-Path $taskRoot "build/verification/$name-audit.txt") -Force
  if($audit -notmatch 'errors=0'){throw "Night audit failed: $case"}
  Write-Output "Passed $case"
 }
 foreach($pair in @(@('e1-on','e1-cpu'),@('e1-off','e1-zero'),@('e2-on','e2-off'))){
  foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
   if((Get-FileHash (Join-Path $taskRoot "build/verification/night-$($pair[0])-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/night-$($pair[1])-$file")).Hash){throw "Image mismatch: $pair $file"}
  }
 }
 Write-Output 'CPU/GPU, zero/off and Episode 2 preservation checks match exactly.'
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
