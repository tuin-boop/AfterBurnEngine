param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$previous=$env:TUINDUKE_LAMP_AUDIT
try {
 $env:TUINDUKE_LAMP_AUDIT='1'
 foreach($device in 0,2){
  $name="lamp-circuits-$device"
  & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -Frames 30 -Width 1280 -Height 720 -GPU -WorldRenderer $device -WorldFields $(if($device){2}else{0}) -Bloom 0 -Monsters 0 -TimeoutSeconds 60 *> (Join-Path $taskRoot "build/$name.log")
  foreach($file in 'lamp-circuit-check.txt','lamp-circuit-check.csv'){
   Copy-Item (Join-Path $runtime $file) (Join-Path $taskRoot "build/verification/$name-$file") -Force
  }
  $text=Get-Content (Join-Path $runtime 'lamp-circuit-check.txt') -Raw
  if($text -notmatch 'errors=0'){throw "Native lamp audit failed on renderer $device"}
  Write-Output "Passed native switch and destructive lamp checks on renderer $device"
 }
 $cpu=Get-Content (Join-Path $taskRoot 'build/verification/lamp-circuits-0-lamp-circuit-check.csv') -Raw
 $gpu=Get-Content (Join-Path $taskRoot 'build/verification/lamp-circuits-2-lamp-circuit-check.csv') -Raw
 if($cpu -ne $gpu){throw 'CPU and GPU lamp source/spill audits differ'}
 Remove-Item Env:TUINDUKE_LAMP_AUDIT
 & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name lamp-episode2-smoke -RuntimeDirectory $runtime -Episode 2 -Level 1 -Frames 30 -Width 1280 -Height 720 -GPU -WorldRenderer 2 -WorldFields 2 -Monsters 1 -Voxels -CompactHUD -TimeoutSeconds 60 *> (Join-Path $taskRoot 'build/lamp-episode2-smoke.log')
 & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name lamp-normal-street -RuntimeDirectory $runtime -SaveSlot 2 -Frames 60 -Width 2560 -Height 1440 -GPU -WorldRenderer 2 -WorldFields 2 -Monsters 1 -Voxels -CompactHUD -BloodStyle 2 -Bloom 100 -RoomContrast 0 -Performance -TimeoutSeconds 60 *> (Join-Path $taskRoot 'build/lamp-normal-street.log')
 Write-Output 'Passed matching CPU/GPU lamp audits, Episode 2 loading and normal 1440p street rendering.'
} finally {$env:TUINDUKE_LAMP_AUDIT=$previous}
