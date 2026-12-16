param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variables='TUINDUKE_DISTANCE_SHADE_AUDIT','TUINDUKE_TEST_LEGACY_DISTANCE_SHADE','TUINDUKE_VERIFY_GPU_WORLD_NODES'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_DISTANCE_SHADE_AUDIT='1'
 Remove-Item Env:TUINDUKE_TEST_LEGACY_DISTANCE_SHADE -ErrorAction SilentlyContinue
 foreach($device in 0,2){
  if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $name="distance-moving-$device"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot 1 -GPU -WorldRenderer $device -WorldFields $(if($device){2}else{0}) -Frames 16 -Move -FrameHashes -Width 1280 -Height 720 -Monsters 0 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  Copy-Item (Join-Path $runtime 'distance-shading-check.txt') (Join-Path $taskRoot "build/verification/$name-audit.txt") -Force
  if((Get-Content (Join-Path $runtime 'distance-shading-check.txt') -Raw) -notmatch 'errors=0'){throw 'Native distance shading audit failed'}
 }
 foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
  if((Get-FileHash (Join-Path $taskRoot "build/verification/distance-moving-0-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/distance-moving-2-$file")).Hash){throw "Moving CPU/GPU mismatch: $file"}
 }
 Write-Output 'Moving CPU/GPU images and frame hashes match; native sector rules passed.'
 Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue
 foreach($legacy in 0,1){
  if($legacy){$env:TUINDUKE_TEST_LEGACY_DISTANCE_SHADE='1'}else{Remove-Item Env:TUINDUKE_TEST_LEGACY_DISTANCE_SHADE -ErrorAction SilentlyContinue}
  $name="distance-disabled-$legacy"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot 1 -GPU -WorldRenderer 2 -WorldFields 2 -Lights 0 -Frames 4 -FrameHashes -Width 1280 -Height 720 -Monsters 0 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
 }
 foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
  if((Get-FileHash (Join-Path $taskRoot "build/verification/distance-disabled-0-$file")).Hash -ne (Get-FileHash (Join-Path $taskRoot "build/verification/distance-disabled-1-$file")).Hash){throw "Lighting-disabled legacy mismatch: $file"}
 }
 Write-Output 'Lighting-disabled rendering preserves native distance shading exactly.'
 Remove-Item Env:TUINDUKE_TEST_LEGACY_DISTANCE_SHADE -ErrorAction SilentlyContinue
 & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name distance-water-rules -RuntimeDirectory $runtime -Episode 1 -Level 3 -SpawnView -GPU -WorldRenderer 2 -WorldFields 2 -Frames 4 -Width 1280 -Height 720 -Monsters 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot 'build/distance-water-rules.log')
 $audit=Get-Content (Join-Path $runtime 'distance-shading-check.txt') -Raw
 Copy-Item (Join-Path $runtime 'distance-shading-check.txt') (Join-Path $taskRoot 'build/verification/distance-water-rules-audit.txt') -Force
 if($audit -notmatch 'underwater_sectors=[1-9]' -or $audit -notmatch 'errors=0'){throw 'Underwater sector rule audit failed'}
 Write-Output 'Underwater sectors retain native visibility in E1L3.'
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
