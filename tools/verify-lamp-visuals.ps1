param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$variables='TUINDUKE_TEST_LEGACY_LAMP_VISUALS','TUINDUKE_TEST_LAMP_STAGE','TUINDUKE_TEST_CAMERA','TUINDUKE_VERIFY_GPU_WORLD_NODES'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process')}
try {
 $env:TUINDUKE_TEST_CAMERA='27904,40960,-6656,512,140'
 foreach($case in @(@{Name='off';Age=-1},@{Name='ignition';Age=8},@{Name='rise';Age=20},@{Name='on';Age=128},@{Name='legacy';Age=128})){
  if($case.Name -eq 'legacy'){$env:TUINDUKE_TEST_LEGACY_LAMP_VISUALS='1'}else{Remove-Item Env:TUINDUKE_TEST_LEGACY_LAMP_VISUALS -ErrorAction SilentlyContinue}
  if($case.Name -eq 'on'){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}else{Remove-Item Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue}
  $env:TUINDUKE_TEST_LAMP_STAGE=[string]$case.Age
  $name='lamp-visual-'+$case.Name
  & $benchmark -Name $name -RuntimeDirectory $runtime -Fixture 701 -Width 1280 -Height 720 -Frames 30 -GPU -WorldRenderer 2 -WorldFields 2 -Bloom 100 -RoomContrast 0 -CompactHUD -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  $log=Get-Content (Join-Path $taskRoot "build/verification/$name-engine.log") -Raw
  if($log -notmatch 'Lamp visuals:[^\r\n]*source_overflow=0'){throw "Missing or saturated lamp sources in $name"}
  Write-Output "Captured $name"
 }
 foreach($v in 'TUINDUKE_TEST_CAMERA','TUINDUKE_TEST_LAMP_STAGE','TUINDUKE_VERIFY_GPU_WORLD_NODES'){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}
 foreach($legacy in 1,0){
  if($legacy){$env:TUINDUKE_TEST_LEGACY_LAMP_VISUALS='1'}else{Remove-Item Env:TUINDUKE_TEST_LEGACY_LAMP_VISUALS -ErrorAction SilentlyContinue}
  $name="lamp-visual-perf-$legacy"
  & $benchmark -Name $name -RuntimeDirectory $runtime -SaveSlot 2 -Width 2560 -Height 1440 -Frames 100 -GPU -WorldRenderer 2 -WorldFields 2 -Monsters 1 -Voxels -CompactHUD -BloodStyle 2 -Bloom 100 -RoomContrast 0 -Performance -FrameLimit 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  Write-Output "Profiled $name"
 }
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
