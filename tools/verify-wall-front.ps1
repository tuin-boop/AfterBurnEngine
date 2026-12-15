param()
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$artifacts=Join-Path $root 'build/verification'
$protected=@("$root/build/playable/TuinDukeEnhanced.ini","$root/build/playable/game0.sav","$root/build/playable/game1.sav")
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
 @{Name='door';SaveSlot=0;Frames=96;TextureFilter=$true}
)
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0';$env:TUINDUKE_TEST_GPU_WORLD='0'
 foreach($case in $cases){
  $argsForCase=$case.Clone();$name=$argsForCase.Name;$argsForCase.Remove('Name')
  if($name -eq 'door'){$env:TUINDUKE_SAVED_DOOR='1'}
  foreach($mode in 'reference','optimized','audit'){
   Remove-Item Env:TUINDUKE_TEST_NO_WALL_FRONT,Env:TUINDUKE_TEST_LEGACY_LIGHT_MATH,Env:TUINDUKE_VERIFY_WALL_FRONT,Env:TUINDUKE_VERIFY_LIGHT_MATH -ErrorAction SilentlyContinue
   if($mode -eq 'reference'){$env:TUINDUKE_TEST_NO_WALL_FRONT='1';$env:TUINDUKE_TEST_LEGACY_LIGHT_MATH='1'}
   if($mode -eq 'audit'){$env:TUINDUKE_VERIFY_WALL_FRONT='1';$env:TUINDUKE_VERIFY_LIGHT_MATH='1'}
   & "$PSScriptRoot/benchmark-playable.ps1" @argsForCase -Name "cpu-quality-$name-$mode" -GPU -Width 1280 -Height 720 -CompactHUD -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
  }
  foreach($file in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   $reference=(Get-FileHash "$artifacts/cpu-quality-$name-reference-$file").Hash
   foreach($mode in 'optimized','audit'){
    if((Get-FileHash "$artifacts/cpu-quality-$name-$mode-$file").Hash -ne $reference){throw "CPU lighting mismatch: $name $mode $file"}
   }
  }
  Write-Output "Reference/optimized/audited indexed images, presented images and frame sequences match: $name"
  Remove-Item Env:TUINDUKE_SAVED_DOOR -ErrorAction SilentlyContinue
 }
}finally{
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Verification changed $p"}}
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_NO_WALL_FRONT,Env:TUINDUKE_TEST_LEGACY_LIGHT_MATH,Env:TUINDUKE_VERIFY_WALL_FRONT,Env:TUINDUKE_VERIFY_LIGHT_MATH,Env:TUINDUKE_SAVED_DOOR -ErrorAction SilentlyContinue
}
