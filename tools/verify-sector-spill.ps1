param([string]$RuntimeDirectory='build/benchmark-runtime',[ValidateRange(0,9)][int]$SaveSlot=9)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$variables='TUINDUKE_SECTOR_SPILL_AUDIT','TUINDUKE_VERIFY_GPU_WORLD_NODES','TUINDUKE_VERIFY_VISIBILITY_CACHE'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_SECTOR_SPILL_AUDIT='1'
 $env:TUINDUKE_VERIFY_VISIBILITY_CACHE='1'
 foreach($device in 0,2){
  if($device){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $name="sector-spill-$device"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -SaveSlot $SaveSlot -GPU -WorldRenderer $device -WorldFields $(if($device){2}else{0}) -Frames 20 -Width 1280 -Height 720 -Monsters 1 -Voxels -CompactHUD -Bloom 100 -RoomContrast 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  $report=Join-Path $taskRoot "build/verification/$name-check.txt"
  Copy-Item (Join-Path $runtime 'sector-spill-check.txt') $report -Force
  $text=Get-Content $report -Raw
  if($text -notmatch 'errors=0' -or $text -notmatch 'closed=0\.000000000000'){throw "Cross-sector spill failed on renderer $device"}
  $edge=Join-Path $taskRoot "build/verification/$name-edge-check.txt"
  Copy-Item (Join-Path $runtime 'sector-edge-check.txt') $edge -Force
  if((Get-Content $edge -Raw) -notmatch 'errors=0'){throw "Rendered sector edge failed on renderer $device"}
  Write-Output "Passed native portal, exact-edge visibility, shade continuity and broken-source checks on renderer $device"
 }
 $cpu=Get-Content (Join-Path $taskRoot 'build/verification/sector-spill-0-check.txt') -Raw
 $gpu=Get-Content (Join-Path $taskRoot 'build/verification/sector-spill-2-check.txt') -Raw
 if($cpu -ne $gpu){throw 'CPU and GPU portal audits differ'}
 $cpu=Get-Content (Join-Path $taskRoot 'build/verification/sector-spill-0-edge-check.txt') -Raw
 $gpu=Get-Content (Join-Path $taskRoot 'build/verification/sector-spill-2-edge-check.txt') -Raw
 if($cpu -ne $gpu){throw 'CPU and GPU edge-shading audits differ'}
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
