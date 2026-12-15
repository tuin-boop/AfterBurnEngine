param([int]$SaveSlot=1)
$ErrorActionPreference='Stop'
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$artifacts=Join-Path (Split-Path $PSScriptRoot -Parent) 'build/verification'
$save=Join-Path (Split-Path $PSScriptRoot -Parent) "build/playable/game$SaveSlot.sav"
$before=(Get-FileHash $save).Hash
try {
 $env:TUINDUKE_TEST_GPU_LIGHTS='0'
 foreach($moving in $false,$true){
  foreach($art in $false,$true){
   $name="wall-palette-$SaveSlot-$moving-$art"
   foreach($reference in $true,$false){
    if($reference){$env:TUINDUKE_TEST_LEGACY_WALL_PALETTE='1';$env:TUINDUKE_TEST_LEGACY_SLOPE_ROWS='1'}
    else{Remove-Item Env:TUINDUKE_TEST_LEGACY_WALL_PALETTE,Env:TUINDUKE_TEST_LEGACY_SLOPE_ROWS -ErrorAction SilentlyContinue}
    & $benchmark -Name "$name-$reference" -SaveSlot $SaveSlot -GPU -Frames 24 -Width 1280 -Height 720 -CompactHUD -TextureFilter:$art -Move:$moving -Bloom 100 -RoomContrast 0 -FrameHashes | Out-Null
   }
   if((Get-FileHash (Join-Path $artifacts "$name-True-frame-hashes.txt")).Hash -ne (Get-FileHash (Join-Path $artifacts "$name-False-frame-hashes.txt")).Hash){throw "Wall-palette frame sequence mismatch: $name"}
   foreach($image in 'original-engine-frame.bmp','presented-frame.bmp'){
    if((Get-FileHash (Join-Path $artifacts "$name-True-$image")).Hash -ne (Get-FileHash (Join-Path $artifacts "$name-False-$image")).Hash){throw "Wall-palette image mismatch: $name $image"}
   }
   Write-Output "Exact original/optimized frame sequence and presented image: $name"
  }
 }
 if((Get-FileHash $save).Hash -ne $before){throw 'Verification changed the save'}
} finally {
 Remove-Item Env:TUINDUKE_TEST_GPU_LIGHTS,Env:TUINDUKE_TEST_LEGACY_WALL_PALETTE,Env:TUINDUKE_TEST_LEGACY_SLOPE_ROWS -ErrorAction SilentlyContinue
}
