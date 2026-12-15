param()
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$artifacts="$root/build/verification"
$protected=@("$root/build/playable/TuinDukeEnhanced.ini")+@(Get-ChildItem "$root/build/playable/game*.sav" | ForEach-Object FullName)
$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
$cases=@(
 @{Name='test2';SaveSlot=1;Frames=12;TextureFilter=$true},
 @{Name='test2-moving';SaveSlot=1;Frames=12;Move=$true;TextureFilter=$true},
 @{Name='test2-original';SaveSlot=1;Frames=12;Move=$true},
 @{Name='test-moving';SaveSlot=0;Frames=12;Move=$true;TextureFilter=$true},
 @{Name='roof';Fixture=100;Frames=4},
 @{Name='space';Episode=2;Level=1;SpawnView=$true;Frames=4},
 @{Name='security';Fixture=502;SecurityAudit=$true;Frames=4;TextureFilter=$true},
 @{Name='karaoke';Episode=3;Level=1;Fixture=1244;Frames=4},
 @{Name='door';SaveSlot=0;Frames=96;TextureFilter=$true},
 @{Name='street-test3';SaveSlot=2;Frames=12;TextureFilter=$true}
)
try {
 $env:TUINDUKE_TEST_GPU_WORLD='0';$env:TUINDUKE_TEST_GPU_LIGHTS='0'
 foreach($case in $cases){
  $argsForCase=$case.Clone();$name=$argsForCase.Name;$argsForCase.Remove('Name')
  if($name -eq 'door'){$env:TUINDUKE_SAVED_DOOR='1'}
  if($name -eq 'street-test3'){$env:TUINDUKE_VERIFY_SCREEN_SAMPLES='1'}
  & "$PSScriptRoot/benchmark-playable.ps1" @argsForCase -Name "flat-quality-$name" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  foreach($file in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   if((Get-FileHash "$artifacts/flat-quality-$name-$file").Hash -ne (Get-FileHash "$artifacts/world-quality-$name-0-$file").Hash){throw "Flat preparation mismatch: $name $file"}
  }
  Write-Output "Original/prepared frames and indexed/presented images match: $name"
  Remove-Item Env:TUINDUKE_SAVED_DOOR,Env:TUINDUKE_VERIFY_SCREEN_SAMPLES -ErrorAction SilentlyContinue
 }
}finally{
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Verification changed $p"}}
 Remove-Item Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_SAVED_DOOR,Env:TUINDUKE_VERIFY_SCREEN_SAMPLES -ErrorAction SilentlyContinue
}
