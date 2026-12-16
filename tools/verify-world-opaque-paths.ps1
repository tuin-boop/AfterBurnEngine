param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$variables='TUINDUKE_TEST_CAMERA','TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL','TUINDUKE_VERIFY_GPU_WORLD_NODES','TUINDUKE_TEST_GPU_LIGHTS','TUINDUKE_TEST_LEGACY_SKY_LIGHTING','TUINDUKE_TEST_PERF_HIDDEN','TUINDUKE_TEST_STABLE_WEAPON','TUINDUKE_TEST_CPU_OPAQUE_REFERENCE'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process');Remove-Item "Env:$v" -ErrorAction SilentlyContinue}
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0';$env:TUINDUKE_TEST_PERF_HIDDEN='1';$env:TUINDUKE_TEST_STABLE_WEAPON='1';$env:TUINDUKE_TEST_CPU_OPAQUE_REFERENCE='1'
 foreach($scene in @(
  @{name='warp';episode=2;level=3;camera='8896,17920,-44544,778,100'},
  @{name='fusion';episode=2;level=4;camera='-29888,128,261632,1617,100'},
  @{name='corridor';episode=3;level=1;camera='9264,-33600,-19968,1024,100'}
 )){
  $env:TUINDUKE_TEST_CAMERA=$scene.camera
  foreach($moving in $false,$true){
   $view=if($moving){'moving'}else{'fixed'}
   foreach($path in 'cpu','gpu','replay'){
    Remove-Item Env:TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL,Env:TUINDUKE_VERIFY_GPU_WORLD_NODES -ErrorAction SilentlyContinue
    if($path -eq 'gpu'){$env:TUINDUKE_VERIFY_GPU_WORLD_NODES='1'}
    if($path -eq 'replay'){$env:TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL='1'}
    $device=if($path -eq 'cpu'){0}else{2};$name="opaque-$($scene.name)-$view-$path"
    & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $RuntimeDirectory -Episode $scene.episode -Level $scene.level -SpawnView -GPU -WorldRenderer $device -WorldFields $device -Move:$moving -Width 2560 -Height 1440 -Frames $(if($moving){16}else{8}) -FrameHashes -Monsters 0 -Voxels -CompactHUD -Weapon 1 -BloodStyle 1 -Bloom 100 -RoomContrast 8 -AllowCPUReplay -TimeoutSeconds 90 *> (Join-Path $taskRoot "build/$name.log")
    $log=Get-Content (Join-Path $taskRoot "build/verification/$name-engine.log") -Raw
    if($path -eq 'gpu' -and ($log -match 'requires original CPU replay' -or $log -notmatch 'CPU_replays=0')){throw "Unexpected CPU replay: $name"}
    if($path -eq 'replay' -and $log -notmatch 'CPU_replays=[1-9]'){throw "Forced replay was not exercised: $name"}
   }
   foreach($path in 'gpu','replay'){
    foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','frame-hashes.txt'){
     $base=Join-Path $taskRoot "build/verification/opaque-$($scene.name)-$view-cpu-$file"
     $actual=Join-Path $taskRoot "build/verification/opaque-$($scene.name)-$view-$path-$file"
     if((Get-FileHash $base).Hash -ne (Get-FileHash $actual).Hash){throw "Image mismatch: $actual"}
    }
   }
   Write-Output "Passed $($scene.name) ${view}: exact CPU, GPU and forced replay captures and frame hashes."
  }
 }
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
