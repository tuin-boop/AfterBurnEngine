$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bench=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$art=Join-Path $root 'build/verification'
$protected=@("$root/build/playable/TuinDukeEnhanced.ini")+@(Get-ChildItem "$root/build/playable/game*.sav" | ForEach-Object FullName)
$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
function Equal-Capture($first,$second){
 foreach($suffix in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
  if((Get-FileHash "$art/$first-$suffix").Hash -ne (Get-FileHash "$art/$second-$suffix").Hash){throw "Voxel image mismatch: $first / $second / $suffix"}
 }
}
try{
 $env:TUINDUKE_TEST_GPU_WORLD_FIELDS='2'
 # Off must retain the pre-voxel, full-quality sprite images exactly.
 foreach($tile in 60,100){
  $env:TUINDUKE_TEST_VOXELS='0';$env:TUINDUKE_TEST_GPU_WORLD='0'
  & $bench -Name "voxel-off-$tile" -Fixture $tile -GPU -Frames 4 -FrameHashes -Bloom 100 -RoomContrast 0 | Out-Null
  Equal-Capture "pickup-final-$tile-0" "voxel-off-$tile"
  Write-Output "Original sprite output unchanged: $tile"
 }
 $env:TUINDUKE_TEST_VOXELS='1';$env:TUINDUKE_VOXEL_AUDIT='1'
 & $bench -Name voxel-final-audit -Fixture 100 -GPU -Frames 4 -VideoAudit | Out-Null
 Copy-Item "$root/build/playable/voxel-check.txt" "$art/voxel-final-check.txt" -Force
 Remove-Item Env:TUINDUKE_VOXEL_AUDIT
 $cases=@(@{Name='atomic';Fixture=100},@{Name='card';Fixture=60},@{Name='actors';Fixture=100;Monsters=1},@{Name='space';Episode=2;Level=1;SpawnView=$true;Monsters=1},@{Name='street';SaveSlot=2;Move=$true;TextureFilter=$true})
 foreach($case in $cases){
  $a=$case.Clone();$name=$a.Name;$a.Remove('Name')
  foreach($world in 0,1){
   $env:TUINDUKE_TEST_GPU_WORLD=[string]$world
   & $bench @a -Name "voxel-$name-$world" -GPU -Frames 4 -FrameHashes -Bloom 100 -CompactHUD | Out-Null
   $log=Get-Content "$art/voxel-$name-$world-engine.log" -Raw
   if($log -notmatch 'Voxel summary: draws=[1-9][0-9]* failed_models=0'){throw "No voxel drawing or model failure: $name"}
  }
  Equal-Capture "voxel-$name-0" "voxel-$name-1"
  Write-Output "Voxel CPU/GPU indexed/presented images and sequence match: $name"
 }
 $env:TUINDUKE_TEST_NO_VOXEL_PACK='1';$env:TUINDUKE_TEST_GPU_WORLD='0'
 & $bench -Name voxel-missing-pack -Fixture 100 -GPU -Frames 4 -FrameHashes -Bloom 100 -RoomContrast 0 | Out-Null
 Equal-Capture 'voxel-off-100' 'voxel-missing-pack'
 Remove-Item Env:TUINDUKE_TEST_NO_VOXEL_PACK
 $env:TUINDUKE_TEST_MISMATCH_VOXEL_MAP='1'
 & $bench -Name voxel-mismatched-map -Fixture 100 -GPU -Frames 4 | Out-Null
 if((Get-Content "$art/voxel-mismatched-map-engine.log" -Raw) -notmatch '0 matching sprite fixes'){throw 'Map checksum guard failed'}
 Write-Output 'Missing pack sprite fallback and mismatched-map guard passed'
}finally{
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Voxel checks changed $p"}}
 Remove-Item Env:TUINDUKE_TEST_GPU_WORLD_FIELDS,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_VOXELS,Env:TUINDUKE_VOXEL_AUDIT,Env:TUINDUKE_TEST_NO_VOXEL_PACK,Env:TUINDUKE_TEST_MISMATCH_VOXEL_MAP -ErrorAction SilentlyContinue
}
