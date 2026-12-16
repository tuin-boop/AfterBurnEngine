param([string]$Name='current',[int]$Frames=90,[int]$Width=1280,[int]$Height=720,[int]$Fixture=1046,[switch]$GPU,[string]$Scene,[switch]$ExactLighting,[switch]$CompactHUD,[int]$Weapon=-1,[int]$FrameLimit=-1,[switch]$SecurityAudit,[int]$Lights=1,[ValidateRange(0,1)][int]$Monsters=0,[switch]$Move,[switch]$Door,[switch]$Reference,[switch]$FrameHashes,[switch]$ControlAudit,[switch]$OldBleed,[int]$Bloom=40,[int]$RoomContrast=-1,[switch]$XBRZ,[ValidateRange(1,4)][int]$XBRZStrength=1,[switch]$HQ4X,[switch]$FilterCapture,[switch]$TextureFilter,[switch]$NearestArt,[int]$ArtScope=0,[switch]$VideoAudit,[int]$ArtCacheMB=96,[switch]$ArtClockWrap,[switch]$MissingArtCache,[int]$ColorBleed=-1,[int]$Episode=0,[int]$Level=0,[switch]$SpawnView,[switch]$Gameplay,[switch]$Idle,[switch]$MenuVoice,[switch]$ColorAudit,[switch]$EpisodeMenu,[int]$MenuSkill=-1,[int]$SaveSlot=-1,[ValidateRange(-1,2)][int]$WorldRenderer=-1,[ValidateRange(-1,2)][int]$WorldFields=-1,[switch]$Walk,[ValidateRange(5,600)][int]$TimeoutSeconds=45,[string]$RuntimeDirectory='',[switch]$BloodCombat,[ValidateRange(-1,2)][int]$BloodStyle=-1,[switch]$Voxels,[switch]$Performance,[switch]$AllowCPUReplay,[switch]$NoCaptureArtifacts)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
if($RuntimeDirectory){$output=(Resolve-Path -LiteralPath $RuntimeDirectory).Path}
$artifacts=Join-Path $taskRoot 'build/verification'
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
$start.UseShellExecute=$false; $start.CreateNoWindow=$true
if($env:TUINDUKE_BENCH_ORIGINAL_WORK -eq '1'){
 $start.EnvironmentVariables['TUINDUKE_TEST_NO_DIRECT_CACHE']='1'
 $start.EnvironmentVariables['TUINDUKE_TEST_NO_VIS_CACHE']='1'
}
foreach($entry in @{
 TUINDUKE_VERIFY='lighting'; TUINDUKE_TEST_FIXTURE=[string]$Fixture;
 TUINDUKE_TEST_FRAMES=[string]$Frames; TUINDUKE_TEST_WIDTH=[string]$Width;
 TUINDUKE_TEST_HEIGHT=[string]$Height; TUINDUKE_TEST_LIGHTS=[string]$Lights;
 TUINDUKE_TEST_MONSTERS=[string]$Monsters; TUINDUKE_TEST_COLOR='1'; TUINDUKE_TEST_BLOOM=[string]$Bloom
}.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
if($ColorAudit){$start.EnvironmentVariables['TUINDUKE_COLOR_WASH_AUDIT']='1'}
if($SaveSlot -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_SAVE_SLOT']=[string]$SaveSlot}
if($MenuSkill -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_MENU_SKILL']=[string]$MenuSkill}
if($EpisodeMenu){$start.EnvironmentVariables['TUINDUKE_TEST_MENU_EPISODE']='1'}
if($MenuVoice){$start.EnvironmentVariables['TUINDUKE_TEST_MENU_VOICE']='1'}
if($Gameplay){$start.EnvironmentVariables['TUINDUKE_VERIFY']='gameplay'}
if($BloodCombat){$start.EnvironmentVariables['TUINDUKE_BLOOD_COMBAT']='1'}
if($BloodStyle -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_BLOOD_STYLE']=[string]$BloodStyle}
if($Voxels){$start.EnvironmentVariables['TUINDUKE_TEST_VOXELS']='1'}
if($Idle){$start.EnvironmentVariables['TUINDUKE_BENCH_IDLE']='1'}
if($WorldRenderer -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_GPU_WORLD']=[string]$WorldRenderer}
if($WorldFields -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_GPU_WORLD_FIELDS']=[string]$WorldFields}
if($GPU){$start.EnvironmentVariables['TUINDUKE_TEST_GPU']='1';$start.EnvironmentVariables['TUINDUKE_GPU_FENCE']='1'}
if($Episode){$start.EnvironmentVariables['TUINDUKE_TEST_EPISODE']=[string]$Episode}
if($Level){$start.EnvironmentVariables['TUINDUKE_TEST_LEVEL']=[string]$Level}
if($SpawnView){$start.EnvironmentVariables['TUINDUKE_TEST_SPAWN_VIEW']='1'}
if($Scene){$start.EnvironmentVariables['TUINDUKE_TEST_SCENE']=$Scene}
if($ExactLighting){$start.EnvironmentVariables['TUINDUKE_TEST_EXACT_LIGHTING']='1'}
if($CompactHUD){$start.EnvironmentVariables['TUINDUKE_TEST_COMPACT_HUD']='1'}
if($Weapon -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_WEAPON']=[string]$Weapon}
if($FrameLimit -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_PACING']='1';$start.EnvironmentVariables['TUINDUKE_TEST_FPS_LIMIT']=[string]$FrameLimit}
if($SecurityAudit){$start.EnvironmentVariables['TUINDUKE_SECURITY_AUDIT']='1'}
if($ControlAudit){$start.EnvironmentVariables['TUINDUKE_CONTROL_AUDIT']='1'}
if($OldBleed){$start.EnvironmentVariables['TUINDUKE_TEST_OLD_BLEED']='1'}
if($XBRZ){$start.EnvironmentVariables['TUINDUKE_TEST_XBRZ']=[string]$XBRZStrength}
if($HQ4X){$start.EnvironmentVariables['TUINDUKE_TEST_FILTER']='4'}
if($FilterCapture){$start.EnvironmentVariables['TUINDUKE_FILTER_CAPTURE']='1'}
if($TextureFilter -or $NearestArt){$start.EnvironmentVariables['TUINDUKE_TEST_TEXTURE_FILTER']='1'}
if($NearestArt){$start.EnvironmentVariables['TUINDUKE_TEST_TEXTURE_NEAREST']='1'}
if($ArtScope){$start.EnvironmentVariables['TUINDUKE_TEST_ART_SCOPE']=[string]$ArtScope}
if($VideoAudit){$start.EnvironmentVariables['TUINDUKE_VIDEO_AUDIT']='1'}
if($Performance){$start.EnvironmentVariables['TUINDUKE_TEST_PERF']='1'}
if($ArtCacheMB -ne 96){$start.EnvironmentVariables['TUINDUKE_TEST_ART_BUDGET_MB']=[string]$ArtCacheMB}
if($ArtClockWrap){$start.EnvironmentVariables['TUINDUKE_TEST_ART_CLOCK_WRAP']='1'}
if($MissingArtCache){$start.EnvironmentVariables['TUINDUKE_TEST_ART_CACHE']='__verification_missing_hq4x_cache__.bin'}
if($ColorBleed -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_COLOR_BLEED']=[string]$ColorBleed}
if($RoomContrast -ge 0){$start.EnvironmentVariables['TUINDUKE_TEST_ROOM_CONTRAST']=[string]$RoomContrast}
if($Move){$start.EnvironmentVariables['TUINDUKE_BENCH_MOVE']='1'}
if($Walk){$start.EnvironmentVariables['TUINDUKE_BENCH_WALK']='1'}
if($Door){$start.EnvironmentVariables['TUINDUKE_BENCH_DOOR']='1'}
if($Reference){$start.EnvironmentVariables['TUINDUKE_TEST_REFERENCE_LIGHTING']='1'}
if($FrameHashes){$start.EnvironmentVariables['TUINDUKE_TEST_FRAME_HASH']='1'}
$nativeProcess=[Diagnostics.Process]::Start($start)
if(!$nativeProcess.WaitForExit($TimeoutSeconds*1000)){$nativeProcess.Kill();throw "Benchmark $Name timed out."}
if($nativeProcess.ExitCode -ne 0){throw "Benchmark failed: $($nativeProcess.ExitCode)"}
$geometryLog=Get-Content (Join-Path $output 'engine.log') -Raw
if($geometryLog -match 'Geometry clipping:[^\r\n]* errors=([1-9]\d*)'){throw "Geometry clipping audit failed: $($Matches[1]) mismatches."}
if($WorldRenderer -gt 0){
 $worldLog=Get-Content (Join-Path $output 'engine.log') -Raw
 if($worldLog -notmatch 'GPU world summary: views=\d+ draws=[1-9]\d* '){
  if(!$AllowCPUReplay -or $worldLog -notmatch 'GPU world summary: views=[1-9]\d* '){throw 'Requested GPU world drawing was not used; refusing to label this a GPU-world measurement.'}
  Write-Output 'GPU scene attempts used CPU replay; reported timings include that fallback.'
 }
}
foreach($file in 'playable-smoke.txt','original-engine-frame.bmp','presented-frame.bmp','engine.log'){
 if($NoCaptureArtifacts -and $file.EndsWith('.bmp')){continue}
 Copy-Item -LiteralPath (Join-Path $output $file) -Destination (Join-Path $artifacts "$Name-$file") -Force
}
if($FrameHashes){Copy-Item (Join-Path $output 'frame-hashes.txt') (Join-Path $artifacts "$Name-frame-hashes.txt") -Force}
if($Performance){Copy-Item (Join-Path $output 'performance.csv') (Join-Path $artifacts "$Name-performance.csv") -Force}
if($EpisodeMenu){Copy-Item (Join-Path $output 'episode-menu-check.txt') (Join-Path $artifacts "$Name-episode-menu-check.txt") -Force}
if($ColorAudit){foreach($file in 'color-wash-check.csv','color-wash-check.txt'){Copy-Item (Join-Path $output $file) (Join-Path $artifacts "$Name-$file") -Force}}
if($VideoAudit){Copy-Item (Join-Path $output 'video-options-check.txt') (Join-Path $artifacts "$Name-video-options-check.txt") -Force}
if($SecurityAudit){foreach($file in 'security-camera-check.txt','camera-stride-check.txt'){Copy-Item (Join-Path $output $file) (Join-Path $artifacts "$Name-$file") -Force}}
if($FilterCapture){Copy-Item (Join-Path $output 'filter-upscaled-frame.bmp') (Join-Path $artifacts "$Name-upscaled-frame.bmp") -Force}
Get-Content (Join-Path $output 'playable-smoke.txt')
