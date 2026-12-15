param([ValidateRange(0,9)][int]$SaveSlot=0,[ValidateRange(15,120)][int]$Frames=60)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$save=Join-Path $taskRoot "build/playable/game$SaveSlot.sav"
$before=(Get-FileHash -LiteralPath $save).Hash
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$common=@{SaveSlot=$SaveSlot;GPU=$true;Frames=$Frames;Width=2560;Height=1440;CompactHUD=$true;TextureFilter=$true;Bloom=100;RoomContrast=0}
$artifacts=Join-Path $taskRoot 'build/verification'
try {
 foreach($move in $false,$true){
  $scene=if($move){'moving'}else{'still'}
  foreach($reference in $true,$false){
   $name="saved-perf-$scene-"+$(if($reference){'reference'}else{'optimized'})
   if($reference){$env:TUINDUKE_BENCH_ORIGINAL_WORK='1'}else{Remove-Item Env:TUINDUKE_BENCH_ORIGINAL_WORK -ErrorAction SilentlyContinue}
   & $benchmark @common -Move:$move -Name $name | Set-Content (Join-Path $artifacts "$name-results.txt")
  }
  $old=(Get-FileHash (Join-Path $artifacts "saved-perf-$scene-reference-original-engine-frame.bmp")).Hash
  $new=(Get-FileHash (Join-Path $artifacts "saved-perf-$scene-optimized-original-engine-frame.bmp")).Hash
  if($old -ne $new){throw "Saved $scene lighting image differs from original shadow traversal."}
 }
 $env:TUINDUKE_VERIFY_VISIBILITY_CACHE='1'
 $audit=$common.Clone();$audit.Frames=15
 & $benchmark @audit -Move -Name saved-perf-shadow-audit | Set-Content (Join-Path $artifacts 'saved-perf-shadow-audit-results.txt')
}finally {
 Remove-Item Env:TUINDUKE_BENCH_ORIGINAL_WORK,Env:TUINDUKE_VERIFY_VISIBILITY_CACHE -ErrorAction SilentlyContinue
 if((Get-FileHash -LiteralPath $save).Hash -ne $before){throw 'Original save file changed.'}
}
Write-Output 'Still/moving image parity, original shadow checks, and save preservation passed.'
