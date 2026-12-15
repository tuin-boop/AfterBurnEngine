param([int]$Frames=180,[int]$SaveSlot=2,[switch]$Combined,[switch]$Move)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$protected=@("$root/build/playable/TuinDukeEnhanced.ini")+@(Get-ChildItem "$root/build/playable/game*.sav" | ForEach-Object FullName)
$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
$rows=@();$prefix=if($Combined){'flat-combined'}else{'flat-front-final'}
if($Move){$prefix+='-moving'}
try{
 $env:TUINDUKE_TEST_GPU_WORLD='0';$env:TUINDUKE_TEST_GPU_LIGHTS='2'
 foreach($disabled in 1,0,0,1){
  if(Get-CimInstance Win32_Process -Filter "Name LIKE 'FortniteClient%'"){throw 'Fortnite is running; hold measurements.'}
  Remove-Item Env:TUINDUKE_TEST_NO_FLAT_FRONT,Env:TUINDUKE_TEST_NO_FLAT_PREPARED -ErrorAction SilentlyContinue
  if($disabled){$env:TUINDUKE_TEST_NO_FLAT_FRONT='1';if($Combined){$env:TUINDUKE_TEST_NO_FLAT_PREPARED='1'}}
  $name="$prefix-$($rows.Count)-$disabled"
  & "$PSScriptRoot/benchmark-playable.ps1" -Name $name -SaveSlot $SaveSlot -GPU -Frames $Frames -Width 2560 -Height 1440 -CompactHUD -TextureFilter -Idle -Bloom 100 -RoomContrast 0 -Move:$Move -FrameHashes | Out-Null
  $data=@{};foreach($line in Get-Content "$root/build/verification/$name-playable-smoke.txt"){if($line -match '^([a-z0-9_]+)=(.*)$'){$data[$matches[1]]=$matches[2]}}
  if($rows.Count -gt 0){if((Get-FileHash "$root/build/verification/$name-frame-hashes.txt").Hash -ne (Get-FileHash "$root/build/verification/$($rows[0].Name)-frame-hashes.txt").Hash){throw 'CPU flat comparison frame mismatch'}}
  $rows+=[pscustomobject]@{Disabled=$disabled;Render_ms=$data.render_ms;Interval_ms=$data.frame_interval_ms;Name=$name}
  $rows|Export-Csv "$root/build/verification/$prefix-timings.csv"
  Write-Output "$name render=$($data.render_ms)ms interval=$($data.frame_interval_ms)ms"
 }
}finally{
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Benchmark changed $p"}}
 Remove-Item Env:TUINDUKE_TEST_NO_FLAT_FRONT,Env:TUINDUKE_TEST_NO_FLAT_PREPARED,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_LIGHTS -ErrorAction SilentlyContinue
}
