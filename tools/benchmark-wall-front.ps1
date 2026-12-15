param([int]$Frames=180,[switch]$Frozen,[switch]$Combined,[switch]$MathOnly)
$ErrorActionPreference='Stop'
$rows=@();$root=Split-Path $PSScriptRoot -Parent
$kind=if($Frozen){'frozen'}else{'live'}
$prefix=if($MathOnly){'math-only'}elseif($Combined){'light-math'}else{'wall-front'}
$protected=@("$root/build/playable/TuinDukeEnhanced.ini","$root/build/playable/game0.sav","$root/build/playable/game1.sav");$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
$env:TUINDUKE_TEST_GPU_LIGHTS='2';$env:TUINDUKE_TEST_GPU_WORLD='0'
try {
 foreach($mode in 1,0,0,1){
  if(Get-CimInstance Win32_Process -Filter "Name LIKE 'FortniteClient%'"){throw 'Fortnite is running; hold measurements.'}
  if($mode -and !$MathOnly){$env:TUINDUKE_TEST_NO_WALL_FRONT='1'}else{Remove-Item Env:TUINDUKE_TEST_NO_WALL_FRONT -ErrorAction SilentlyContinue}
  if(($Combined -or $MathOnly) -and $mode){$env:TUINDUKE_TEST_LEGACY_LIGHT_MATH='1'}else{Remove-Item Env:TUINDUKE_TEST_LEGACY_LIGHT_MATH -ErrorAction SilentlyContinue}
  $name="$prefix-$kind-$($rows.Count)-$mode"
  & "$PSScriptRoot/benchmark-playable.ps1" -Name $name -SaveSlot 1 -GPU -Frames $Frames -Width 2560 -Height 1440 -CompactHUD -TextureFilter -Move -Gameplay:(!$Frozen) -Idle -Bloom 100 -RoomContrast 0 | Out-Null
  $data=@{};foreach($line in Get-Content "$root/build/verification/$name-playable-smoke.txt"){if($line -match '^([a-z0-9_]+)=(.*)$'){$data[$matches[1]]=$matches[2]}}
  $rows+=[pscustomobject]@{Disabled=$mode;Render_ms=$data.render_ms;Interval_ms=$data.frame_interval_ms;Name=$name}
  $rows|Export-Csv "$root/build/verification/$prefix-$kind-timings.csv"
  Write-Output "$name render=$($data.render_ms)ms frame=$($data.frame_interval_ms)ms"
 }
}finally{foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Benchmark changed $p"}};Remove-Item Env:TUINDUKE_TEST_LEGACY_LIGHT_MATH,Env:TUINDUKE_TEST_NO_WALL_FRONT,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_LIGHTS -ErrorAction SilentlyContinue}
