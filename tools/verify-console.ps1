$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$bench=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$art=Join-Path $root 'build/verification'
$protected=@("$root/build/playable/TuinDukeEnhanced.ini")+@(Get-ChildItem "$root/build/playable/game*.sav" | ForEach-Object FullName)
$hashes=@{};foreach($p in $protected){$hashes[$p]=(Get-FileHash $p).Hash}
try{
 $env:TUINDUKE_CONSOLE_AUDIT='1';$env:TUINDUKE_TEST_CONSOLE_CAPTURE='1'
 & $bench -Name console-final -Fixture 100 -GPU -Frames 4 -CompactHUD -VideoAudit | Out-Null
 Copy-Item "$root/build/playable/console-check.txt" "$art/console-final-check.txt" -Force
 if((Get-Content "$art/console-final-check.txt" -Raw) -notmatch 'errors=0'){throw 'Console input/cheat audit failed'}
 Remove-Item Env:TUINDUKE_TEST_CONSOLE_CAPTURE
 & $bench -Name console-live -Fixture 100 -GPU -Frames 4 -Gameplay -Idle -CompactHUD -Monsters 1 | Out-Null
 Copy-Item "$root/build/playable/console-check.txt" "$art/console-live-check.txt" -Force
 if((Get-Content "$art/console-live-check.txt" -Raw) -notmatch 'errors=0'){throw 'Console normal-clock pause audit failed'}
 Remove-Item Env:TUINDUKE_CONSOLE_AUDIT
 $cases=@(@{Name='sprite-card';Fixture=60;Reference='pickup-final-60-0';World=0;Voxels=0;HUD=$false},@{Name='voxel-cpu';Fixture=100;Reference='voxel-atomic-0';World=0;Voxels=1;HUD=$true},@{Name='voxel-gpu';Fixture=100;Reference='voxel-atomic-1';World=1;Voxels=1;HUD=$true})
 foreach($case in $cases){
  $env:TUINDUKE_TEST_VOXELS=[string]$case.Voxels;$env:TUINDUKE_TEST_GPU_WORLD=[string]$case.World;$env:TUINDUKE_TEST_GPU_WORLD_FIELDS='2'
  $name="console-regression-$($case.Name)"
  & $bench -Name $name -Fixture $case.Fixture -GPU -Frames 4 -FrameHashes -Bloom 100 -CompactHUD:$case.HUD | Out-Null
  foreach($suffix in 'frame-hashes.txt','original-engine-frame.bmp','presented-frame.bmp'){
   if((Get-FileHash "$art/$name-$suffix").Hash -ne (Get-FileHash "$art/$($case.Reference)-$suffix").Hash){throw "Console-off regression: $name $suffix"}
  }
  Write-Output "Console closed: original sequence/indexed/presented output unchanged ($($case.Name))"
 }
 Write-Output 'Native console key/character routing, Tab list, cheats, history, bounds and clock pause passed'
}finally{
 foreach($p in $protected){if((Get-FileHash $p).Hash -ne $hashes[$p]){throw "Console checks changed $p"}}
 Remove-Item Env:TUINDUKE_CONSOLE_AUDIT,Env:TUINDUKE_TEST_CONSOLE_CAPTURE,Env:TUINDUKE_TEST_VOXELS,Env:TUINDUKE_TEST_GPU_WORLD,Env:TUINDUKE_TEST_GPU_WORLD_FIELDS -ErrorAction SilentlyContinue
}
