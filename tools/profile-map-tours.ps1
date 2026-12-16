param([string]$RuntimeDirectory='build/benchmark-runtime',[string]$Prefix='map-tour',[string[]]$Maps=@(),[int]$Width=2560,[int]$Height=1440)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$runtime=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
$manifest=Get-Content (Join-Path $taskRoot 'build/map-tours/manifest.json') -Raw | ConvertFrom-Json
if($Maps.Count){$manifest=@($manifest | Where-Object {$_.map -in $Maps})}
$variables='TUINDUKE_CAMERA_TOUR','TUINDUKE_TEST_CAMERA','TUINDUKE_WORLD_AUDIT_PIXEL','TUINDUKE_VERIFY_GPU_WORLD_NODES','TUINDUKE_TEST_OPTIONS_PAGE','TUINDUKE_TEST_NIGHT','TUINDUKE_TEST_NIGHT_DARKNESS','TUINDUKE_TEST_LEGACY_SKY_LIGHTING','TUINDUKE_TEST_GPU_WORLD_DISPATCH_FAIL','TUINDUKE_TEST_WORLD_COMMAND_LIMIT','TUINDUKE_TEST_STABLE_WEAPON','TUINDUKE_TEST_PERF_HIDDEN','TUINDUKE_TEST_GPU_LIGHTS'
$saved=@{};foreach($v in $variables){$saved[$v]=[Environment]::GetEnvironmentVariable($v,'Process');Remove-Item "Env:$v" -ErrorAction SilentlyContinue}
try {
 $env:TUINDUKE_TEST_NIGHT='1';$env:TUINDUKE_TEST_NIGHT_DARKNESS='75';$env:TUINDUKE_TEST_STABLE_WEAPON='1';$env:TUINDUKE_TEST_GPU_LIGHTS='0'
 $errors=@();$index=0
 foreach($map in $manifest){
  $index++;$name="$Prefix-$($map.map.Replace('.MAP',''))";$env:TUINDUKE_CAMERA_TOUR=$map.path
  Write-Output "[$index/$($manifest.Count)] $($map.map) $($map.title): $($map.poses.Count) viewpoints"
  try {
   & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $name -RuntimeDirectory $runtime -Episode $map.episode -Level $map.level -SpawnView -GPU -WorldRenderer 2 -WorldFields 2 -Width $Width -Height $Height -Frames $map.frames -Monsters 0 -Voxels -CompactHUD -Weapon 1 -BloodStyle 1 -Bloom 100 -RoomContrast 8 -Performance -AllowCPUReplay -NoCaptureArtifacts -TimeoutSeconds 180 *> (Join-Path $taskRoot "build/$name.log")
   Write-Output "Completed $($map.map)"
  } catch {
   $errors+=@{map=$map.map;error=$_.Exception.Message}
   Copy-Item (Join-Path $runtime 'engine.log') (Join-Path $taskRoot "build/verification/$name-error-engine.log") -Force
   Write-Output "FAILED $($map.map): $($_.Exception.Message)"
  }
  ConvertTo-Json -InputObject @($errors) | Set-Content (Join-Path $taskRoot "build/$Prefix-errors.json")
 }
 Write-Output "Finished $index maps; errors=$($errors.Count)"
} finally {foreach($v in $variables){if($null -eq $saved[$v]){Remove-Item "Env:$v" -ErrorAction SilentlyContinue}else{[Environment]::SetEnvironmentVariable($v,$saved[$v],'Process')}}}
