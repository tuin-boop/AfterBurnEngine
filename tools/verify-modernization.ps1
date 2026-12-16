param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$variables='TUINDUKE_MODERN_AUDIT','TUINDUKE_TEST_PERF','TUINDUKE_TEST_CAMERA','TUINDUKE_TEST_IMPACT_CAPTURE','TUINDUKE_TEST_SMOOTH_WEAPONS','TUINDUKE_CONSOLE_AUDIT'
$saved=@{}
foreach($name in $variables){$saved[$name]=[Environment]::GetEnvironmentVariable($name,'Process')}
try {
 $env:TUINDUKE_MODERN_AUDIT='1';$env:TUINDUKE_TEST_PERF='1'
 $env:TUINDUKE_TEST_CAMERA='-603,43695,-1763,1024,100'
 & $benchmark -Name modern-gpu -RuntimeDirectory $runtime -SaveSlot 7 -GPU -WorldRenderer 2 -WorldFields 2 -Width 1280 -Height 720 -Frames 120 -Gameplay -Walk -Voxels -CompactHUD -VideoAudit -FrameLimit 144 -TimeoutSeconds 60
 foreach($file in 'impact-check.txt','weapon-motion-check.txt'){
  $text=Get-Content (Join-Path $runtime $file) -Raw
  if($text -notmatch 'errors=0'){throw "Native audit failed: $file"}
  Copy-Item (Join-Path $runtime $file) (Join-Path $taskRoot "build/verification/modern-$file") -Force
 }
 $motion=Get-Content (Join-Path $taskRoot 'build/verification/modern-gpu-engine.log') -Raw
 if($motion -notmatch 'Weapon motion: enabled=1 interpolated_frames=[1-9]\d* fractional_frames=[1-9]\d*'){throw 'No native fractional weapon interpolation observed.'}
 $rows=Import-Csv (Join-Path $runtime 'performance.csv')
 if($rows.Count -lt 100){throw 'Performance history incomplete.'}
 $gpuRows=@($rows | Where-Object { $_.gpu_world_ms -and [double]::Parse($_.gpu_world_ms,[Globalization.CultureInfo]::InvariantCulture) -gt 0 })
 if($gpuRows.Count -lt 90){throw 'Asynchronous GPU timestamps not collected.'}
 Copy-Item (Join-Path $runtime 'performance.csv') (Join-Path $taskRoot 'build/verification/modern-gpu-performance.csv') -Force
 Remove-Item Env:TUINDUKE_MODERN_AUDIT
 foreach($kind in 0..2){
  $env:TUINDUKE_TEST_IMPACT_CAPTURE=[string]$kind
  & $benchmark -Name "modern-impact-$kind" -RuntimeDirectory $runtime -SaveSlot 7 -GPU -WorldRenderer 0 -WorldFields 0 -Width 1280 -Height 720 -Frames 24 -Gameplay -Idle -CompactHUD -FrameLimit 60 -TimeoutSeconds 60
  $text=Get-Content (Join-Path $taskRoot "build/verification/modern-impact-$kind-engine.log") -Raw
  if($text -notmatch 'Impact effects: enabled=1 dust=(\d+) sparks=(\d+) glass=(\d+) drawn=([1-9]\d*)'){throw "Impact render failed for material $kind"}
  if([int]$Matches[($kind+1)] -eq 0){throw "Missing impact particles for material $kind"}
 }
 Remove-Item Env:TUINDUKE_TEST_IMPACT_CAPTURE
 Remove-Item Env:TUINDUKE_TEST_CAMERA
 $env:TUINDUKE_CONSOLE_AUDIT='1'
 & $benchmark -Name modern-combat -RuntimeDirectory $runtime -GPU -WorldRenderer 2 -WorldFields 2 -Width 1280 -Height 720 -Frames 180 -Gameplay -Idle -BloodCombat -Monsters 1 -BloodStyle 2 -Voxels -CompactHUD -FrameLimit 60 -TimeoutSeconds 60
 $audio=Get-Content (Join-Path $runtime 'native-audio-status.txt') -Raw
 foreach($metric in 'invalid_audio','underruns','write_errors'){if($audio -notmatch "(?m)^$metric=0\r?$" ){throw "Combat audio failed: $metric"}}
 Copy-Item (Join-Path $runtime 'native-audio-status.txt') (Join-Path $taskRoot 'build/verification/modern-combat-audio.txt') -Force
 $env:TUINDUKE_TEST_SMOOTH_WEAPONS='0'
 Remove-Item Env:TUINDUKE_CONSOLE_AUDIT
 & $benchmark -Name modern-motion-off -RuntimeDirectory $runtime -SaveSlot 7 -GPU -WorldRenderer 0 -WorldFields 0 -Width 640 -Height 400 -Frames 30 -Gameplay -Walk -CompactHUD -FrameLimit 60 -TimeoutSeconds 60
 $text=Get-Content (Join-Path $taskRoot 'build/verification/modern-motion-off-engine.log') -Raw
 if($text -notmatch 'Weapon motion: enabled=0 interpolated_frames=0 fractional_frames=0'){throw 'Weapon motion off did not bypass interpolation.'}
 Write-Output "Modernization checks passed: native impact routing/clipping/expiry/RNG, fractional weapon motion and bypass, menu choices, async GPU timestamps ($($gpuRows.Count) frames), live CPU timing, console, combat and audio."
} finally {
 foreach($name in $variables){[Environment]::SetEnvironmentVariable($name,$saved[$name],'Process')}
}
