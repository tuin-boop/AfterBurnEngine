param([switch]$LightingOnly,[switch]$ModernOnly,[switch]$ClassicOnly,[switch]$TextureFilter)
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$output = Join-Path $taskRoot 'build\playable'
$artifacts = Join-Path $taskRoot 'build\verification'
New-Item -ItemType Directory -Force -Path $artifacts | Out-Null
function Invoke-NativeCheck([string]$name,[string]$mode,[int]$frames,[int]$lights,[bool]$noSources=$false,[int]$width=640,[int]$height=400,[int]$color=1,[int]$fixture=701,[int]$monsters=1,[int]$bloom=0,[int]$explosionAge=-1) {
    $start = [System.Diagnostics.ProcessStartInfo]::new()
    $start.FileName = Join-Path $output 'TuinDukeEnhanced.exe'
    $start.WorkingDirectory = $output
    $start.UseShellExecute = $false
    $start.CreateNoWindow = $true
    $start.WindowStyle = [System.Diagnostics.ProcessWindowStyle]::Hidden
    $start.EnvironmentVariables['TUINDUKE_VERIFY'] = $mode
    $start.EnvironmentVariables['TUINDUKE_TEST_FRAMES'] = [string]$frames
    $start.EnvironmentVariables['TUINDUKE_TEST_LIGHTS'] = [string]$lights
    $start.EnvironmentVariables['TUINDUKE_TEST_WIDTH'] = [string]$width
    $start.EnvironmentVariables['TUINDUKE_TEST_HEIGHT'] = [string]$height
    $start.EnvironmentVariables['TUINDUKE_TEST_COLOR'] = [string]$color
    $start.EnvironmentVariables['TUINDUKE_TEST_FIXTURE'] = [string]$fixture
    $start.EnvironmentVariables['TUINDUKE_TEST_MONSTERS'] = [string]$monsters
    $start.EnvironmentVariables['TUINDUKE_TEST_MONSTER_TOGGLE'] = '1'
    $start.EnvironmentVariables['TUINDUKE_TEST_BLOOM'] = [string]$bloom
    if($TextureFilter){$start.EnvironmentVariables['TUINDUKE_TEST_TEXTURE_FILTER']='1'}
    if($explosionAge -ge 0){
        $start.EnvironmentVariables['TUINDUKE_TEST_EXPLOSION_AGE']=[string]$explosionAge
        $start.EnvironmentVariables['TUINDUKE_TEST_TRANSIENT_ONLY']='1'
    }
    if ($noSources) { $start.EnvironmentVariables['TUINDUKE_TEST_NO_SOURCES']='1' }
    if ($mode -eq 'gameplay') { $start.EnvironmentVariables['TUINDUKE_RECORD_AUDIO']='1' }
    $nativeProcess = [System.Diagnostics.Process]::Start($start)
    if (!$nativeProcess.WaitForExit(30000)) { $nativeProcess.Kill(); throw "Native check '$name' exceeded 30 seconds." }
    if ($nativeProcess.ExitCode -ne 0) { throw "Native check '$name' failed with exit $($nativeProcess.ExitCode)." }
    foreach ($file in 'original-engine-frame.bmp','presented-frame.bmp','engine.log','playable-smoke.txt','native-audio-status.txt','monster-toggle-check.txt') {
        Copy-Item -LiteralPath (Join-Path $output $file) -Destination (Join-Path $artifacts "$name-$file") -Force
    }
    $log = Get-Content -LiteralPath (Join-Path $output 'engine.log') -Raw
    if ($log -notmatch 'Native MIDI: .*status 0' -or $log -notmatch 'Native audio: waveOut') { throw "Native audio initialization failed in '$name'." }
    $monsterCheck = Get-Content -LiteralPath (Join-Path $output 'monster-toggle-check.txt') -Raw
    if ($monsterCheck -notmatch 'monsters_hidden=[1-9]' -or $monsterCheck -notmatch 'restore_errors=0') { throw "Monster toggle failed in '$name': $monsterCheck" }
    Write-Output "Completed $name."
}
if (!$ModernOnly) {
 Invoke-NativeCheck 'lights-off' 'lighting' 40 0
 Invoke-NativeCheck 'lights-on' 'lighting' 40 1
 Invoke-NativeCheck 'zero-source' 'lighting' 40 1 $true
}

Add-Type -TypeDefinition @'
using System;
public static class TuinFrameCheck {
 public static string CompareRgb(byte[] before,byte[] after) {
  int width=BitConverter.ToInt32(before,18),height=Math.Abs(BitConverter.ToInt32(before,22));
  if(width!=BitConverter.ToInt32(after,18)||height!=Math.Abs(BitConverter.ToInt32(after,22)))throw new Exception("RGB capture dimensions differ.");
  if(BitConverter.ToInt16(before,28)!=32||BitConverter.ToInt16(after,28)!=32)throw new Exception("Expected RGB captures.");
  int start=BitConverter.ToInt32(before,10),other=BitConverter.ToInt32(after,10),changed=0,darker=0,hud=0;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
   int a=start+(y*width+x)*4,b=other+(y*width+x)*4;bool diff=false;
   for(int c=0;c<3;c++){if(before[a+c]!=after[b+c])diff=true;if(before[a+c]>after[b+c])darker++;}
   if(diff){changed++;if(y>=height*5/6)hud++;}
  }
  return String.Format("changed={0}\ndarker_channels={1}\nhud_changed={2}\n",changed,darker,hud);
 }
 public static string Compare(byte[] before,byte[] after) {
  int width=BitConverter.ToInt32(before,18),height=Math.Abs(BitConverter.ToInt32(before,22));
  if(width!=BitConverter.ToInt32(after,18)||height!=Math.Abs(BitConverter.ToInt32(after,22)))throw new Exception("Capture dimensions differ.");
  if(BitConverter.ToInt16(before,28)!=8||BitConverter.ToInt16(after,28)!=8)throw new Exception("Expected palette captures.");
  int start=BitConverter.ToInt32(before,10),other=BitConverter.ToInt32(after,10),pitch=(width+3)&~3;
  int changed=0,brighter=0,darker=0,hud=0;long delta=0;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++) {
   int a=before[start+y*pitch+x],b=after[other+y*pitch+x];if(a==b)continue;
   changed++;if(y>=height*5/6)hud++;
   int ia=54+a*4,ib=54+b*4;
   int oldLight=before[ia+2]*299+before[ia+1]*587+before[ia]*114;
   int newLight=after[ib+2]*299+after[ib+1]*587+after[ib]*114;
   if(newLight>oldLight)brighter++;else if(newLight<oldLight)darker++;
   delta+=newLight-oldLight;
  }
  return String.Format("changed={0}\nbrighter={1}\ndarker={2}\nhud_changed={3}\nluminance_delta={4}\n",changed,brighter,darker,hud,delta);
 }
}
'@
if (!$ModernOnly) {
$classic = [IO.File]::ReadAllBytes((Join-Path $artifacts 'lights-off-original-engine-frame.bmp'))
$lit = [IO.File]::ReadAllBytes((Join-Path $artifacts 'lights-on-original-engine-frame.bmp'))
$zero = [IO.File]::ReadAllBytes((Join-Path $artifacts 'zero-source-original-engine-frame.bmp'))
$lightingReport = [TuinFrameCheck]::Compare($classic,$lit)
$zeroReport = [TuinFrameCheck]::Compare($classic,$zero)
"Lighting A/B:`n$lightingReport`nZero-source raster check:`n$zeroReport" |
    Set-Content -LiteralPath (Join-Path $artifacts 'lighting-comparison.txt') -Encoding Ascii
Write-Output $lightingReport
Write-Output "Zero-source raster check:`n$zeroReport"
if ($lightingReport -notmatch 'brighter=[1-9]' -or $lightingReport -notmatch 'hud_changed=0') { throw 'Lighting did not brighten the world cleanly.' }
if ($zeroReport -notmatch '^changed=0') { throw 'No-source rendering differs from the original path.' }
}
if($ClassicOnly){exit 0}
Invoke-NativeCheck 'neon-white' 'lighting' 5 1 $false 640 400 0 1046
Invoke-NativeCheck 'neon-color' 'lighting' 5 1 $false 640 400 1 1046
$neutral = [IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-white-original-engine-frame.bmp'))
$colored = [IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-color-original-engine-frame.bmp'))
$colorReport = [TuinFrameCheck]::Compare($neutral,$colored)
$colorReport | Set-Content -LiteralPath (Join-Path $artifacts 'colored-comparison.txt')
if ($colorReport -notmatch '^changed=[1-9]' -or $colorReport -notmatch 'hud_changed=0') { throw "Colored light verification failed: $colorReport" }
Invoke-NativeCheck 'neon-bloom' 'lighting' 5 1 $false 640 400 1 1046 0 60
Invoke-NativeCheck 'neon-no-bloom' 'lighting' 5 1 $false 640 400 1 1046 0 0
$bloomReport = [TuinFrameCheck]::CompareRgb([IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-no-bloom-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-bloom-presented-frame.bmp')))
$bloomReport | Set-Content -LiteralPath (Join-Path $artifacts 'bloom-comparison.txt')
Write-Output "Bloom A/B:`n$bloomReport"
if($bloomReport -notmatch '^changed=[1-9]' -or $bloomReport -notmatch 'darker_channels=0' -or $bloomReport -notmatch 'hud_changed=0'){throw "Bloom verification failed: $bloomReport"}
Invoke-NativeCheck 'explosion-peak' 'lighting' 5 1 $false 640 400 1 1046 0 0 0
Invoke-NativeCheck 'explosion-fading' 'lighting' 5 1 $false 640 400 1 1046 0 0 36
Invoke-NativeCheck 'explosion-expired' 'lighting' 5 1 $false 640 400 1 1046 0 0 72
$expired=[IO.File]::ReadAllBytes((Join-Path $artifacts 'explosion-expired-original-engine-frame.bmp'))
$peak=[IO.File]::ReadAllBytes((Join-Path $artifacts 'explosion-peak-original-engine-frame.bmp'))
$fading=[IO.File]::ReadAllBytes((Join-Path $artifacts 'explosion-fading-original-engine-frame.bmp'))
$peakReport=[TuinFrameCheck]::Compare($expired,$peak)
$fadeReport=[TuinFrameCheck]::Compare($fading,$peak)
"Peak versus expired:`n$peakReport`nPeak versus fading:`n$fadeReport" | Set-Content -LiteralPath (Join-Path $artifacts 'explosion-comparison.txt')
foreach($report in $peakReport,$fadeReport){if($report -notmatch 'brighter=[1-9]' -or $report -notmatch 'hud_changed=0' -or $report -notmatch 'luminance_delta=[1-9]'){throw "Explosion light did not fade cleanly: $report"}}
foreach($case in @(@('explosion-peak',1),@('explosion-fading',1),@('explosion-expired',0))){
    $report=Get-Content -LiteralPath (Join-Path $artifacts "$($case[0])-playable-smoke.txt") -Raw
    if($report -notmatch "transient_lights=$($case[1])"){throw "Explosion lifetime failed for $($case[0])"}
    $log=Get-Content -LiteralPath (Join-Path $artifacts "$($case[0])-engine.log") -Raw
    if($log -notmatch 'Original explosion spawn: sprite=\d+ transient_lights=1'){throw 'Original spawn did not create an explosion light.'}
}
Invoke-NativeCheck 'widescreen' 'lighting' 5 1 $false 1280 720 1 1046 0
Invoke-NativeCheck 'fullhd' 'lighting' 5 1 $false 1920 1080 1 1046 0
foreach ($capture in @(@('widescreen',1280,720),@('fullhd',1920,1080))) {
    $bmp=[IO.File]::ReadAllBytes((Join-Path $artifacts "$($capture[0])-original-engine-frame.bmp"))
    if ([BitConverter]::ToInt32($bmp,18) -ne $capture[1] -or [Math]::Abs([BitConverter]::ToInt32($bmp,22)) -ne $capture[2]) { throw 'Widescreen resolution did not apply.' }
}
if (!$LightingOnly) {
    Invoke-NativeCheck 'gameplay' 'gameplay' 1200 1
    $report = Get-Content -LiteralPath (Join-Path $output 'playable-smoke.txt') -Raw
    $audio = Get-Content -LiteralPath (Join-Path $output 'native-audio-status.txt') -Raw
    $values = @{}
    foreach ($line in ($report -split '\r?\n')) { if ($line -match '^([a-z_]+)=(-?\d+)$') { $values[$matches[1]]=[long]$matches[2] } }
    if ($values['start_ammo'] -le $values['end_ammo']) { throw 'Gameplay check did not fire the pistol.' }
    if ($values['start_x'] -eq $values['end_x'] -and $values['start_y'] -eq $values['end_y']) { throw 'Gameplay check did not move the player.' }
    if ($audio -notmatch 'nonzero_frames=[1-9]' -or $audio -notmatch 'completed=[1-9]') { throw 'No sound reached the native mixer/output buffers.' }
    Copy-Item -LiteralPath (Join-Path $output 'native-audio-capture.wav') -Destination $artifacts -Force
    Write-Output $report
    Write-Output $audio
}
