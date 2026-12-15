param([switch]$FilterOnly)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
$artifacts=Join-Path $taskRoot 'build/verification'
function Invoke-GpuCheck([string]$name,[int]$gpu,[int]$bloom,[int]$width=640,[int]$height=400,[switch]$Fail,[switch]$Resize,[switch]$XBRZ,[int]$FilterMode=1,[switch]$Cycle,[switch]$HQ4X){
    $start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
    $start.UseShellExecute=$false;$start.CreateNoWindow=$true
    foreach($entry in @{
        TUINDUKE_VERIFY='lighting';TUINDUKE_TEST_FRAMES='8';TUINDUKE_TEST_LIGHTS='1';
        TUINDUKE_TEST_FIXTURE='701';TUINDUKE_TEST_COLOR='1';TUINDUKE_TEST_MONSTERS='0';
        TUINDUKE_TEST_BLOOM=[string]$bloom;TUINDUKE_TEST_GPU=[string]$gpu;
        TUINDUKE_TEST_WIDTH=[string]$width;TUINDUKE_TEST_HEIGHT=[string]$height
    }.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
    if($Fail){$start.EnvironmentVariables['TUINDUKE_TEST_GPU_FAIL']='1'}
    if($Resize){$start.EnvironmentVariables['TUINDUKE_TEST_GPU_RESIZE']='1'}
    if($Cycle){$start.EnvironmentVariables['TUINDUKE_TEST_GPU_FILTER_CYCLE']='1'}
    if($XBRZ){$start.EnvironmentVariables['TUINDUKE_TEST_XBRZ']=[string]$FilterMode;$start.EnvironmentVariables['TUINDUKE_VIDEO_AUDIT']='1'}
    if($HQ4X){$start.EnvironmentVariables['TUINDUKE_TEST_FILTER']='4';$start.EnvironmentVariables['TUINDUKE_VIDEO_AUDIT']='1'}
    $process=[Diagnostics.Process]::Start($start)
    if(!$process.WaitForExit(30000)){$process.Kill();throw "$name timed out"}
    if($process.ExitCode -ne 0){throw "$name exited with $($process.ExitCode)"}
    foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','playable-smoke.txt','engine.log','mouse-options-check.txt'){
        Copy-Item -LiteralPath (Join-Path $output $file) -Destination (Join-Path $artifacts "$name-$file") -Force
    }
    $report=Get-Content (Join-Path $output 'playable-smoke.txt') -Raw
    $expected=if($Fail){0}else{$gpu}
    if($report -notmatch "gpu_presentation=$expected"){throw "$name used the wrong backend: $report"}
    if((Get-Content (Join-Path $output 'mouse-options-check.txt') -Raw) -notmatch 'errors=0'){throw 'Mouse option checks failed'}
    if($XBRZ -or $HQ4X){
        $check=Get-Content (Join-Path $output 'video-options-check.txt') -Raw
        if($check -notmatch 'errors=0'){throw $check}
        Copy-Item (Join-Path $output 'video-options-check.txt') (Join-Path $artifacts "$name-video-options-check.txt") -Force
        if(!$Fail -and (Get-Content (Join-Path $output 'engine.log') -Raw) -notmatch 'GPU (xBRZ|HQ4x) targets:'){throw 'Pixel filter did not run'}
    }
    Write-Output "Completed $name."
}
Add-Type -TypeDefinition @'
using System;
public static class TuinGpuCheck {
 public static string Filter(byte[] sharp,byte[] filtered,byte[] originalA,byte[] originalB){
  if(originalA.Length!=originalB.Length)throw new Exception("xBRZ changed the renderer size");
  for(int p=0;p<originalA.Length;p++)if(originalA[p]!=originalB[p])throw new Exception("xBRZ changed original rendered pixels");
  int w=BitConverter.ToInt32(sharp,18),h=Math.Abs(BitConverter.ToInt32(sharp,22)),offset=BitConverter.ToInt32(sharp,10),world=0,hud=0;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   int p=offset+(y*w+x)*4;
   if(sharp[p]!=filtered[p]||sharp[p+1]!=filtered[p+1]||sharp[p+2]!=filtered[p+2]){if(y<h*5/6)world++;else hud++;}
  }
  if(world<100||hud<100)throw new Exception("xBRZ did not filter the whole image");
  return "xbrz_world_pixels="+world+"\nxbrz_hud_pixels="+hud+"\noriginal_render_changed=0";
 }
 public static void Palette(byte[] indexed,byte[] rgb) {
  int w=BitConverter.ToInt32(indexed,18),h=Math.Abs(BitConverter.ToInt32(indexed,22));
  if(w!=BitConverter.ToInt32(rgb,18)||h!=Math.Abs(BitConverter.ToInt32(rgb,22)))throw new Exception("GPU size mismatch");
  int a=BitConverter.ToInt32(indexed,10),b=BitConverter.ToInt32(rgb,10);
  for(int p=0;p<w*h;p++)for(int c=0;c<3;c++)
   if(indexed[54+indexed[a+p]*4+c]!=rgb[b+p*4+c])throw new Exception("GPU changed an original palette pixel at "+p);
 }
 public static string Bloom(byte[] before,byte[] after) {
  int w=BitConverter.ToInt32(before,18),h=Math.Abs(BitConverter.ToInt32(before,22)),a=BitConverter.ToInt32(before,10),b=BitConverter.ToInt32(after,10);
  int changed=0,hud=0,darker=0;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   bool diff=false;for(int c=0;c<3;c++){int v=before[a+(y*w+x)*4+c],n=after[b+(y*w+x)*4+c];if(n!=v)diff=true;if(n<v)darker++;}
   if(diff){changed++;if(y>=h*5/6)hud++;}
  }
  if(changed==0||hud!=0||darker!=0)throw new Exception("GPU bloom invalid: changed="+changed+" HUD="+hud+" darker="+darker);
  return "glow_pixels="+changed+"\nhud_changed="+hud+"\ndarker_channels="+darker;
 }
}
'@
Invoke-GpuCheck 'gpu-sharp' 1 0
[TuinGpuCheck]::Palette([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')))
if(!$FilterOnly){
Invoke-GpuCheck 'gpu-glow' 1 60
$glow=[TuinGpuCheck]::Bloom([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-glow-presented-frame.bmp')))
$glow|Set-Content (Join-Path $artifacts 'gpu-comparison.txt');Write-Output $glow
Invoke-GpuCheck 'gpu-fullhd' 1 40 1920 1080
Invoke-GpuCheck 'gpu-1440p' 1 40 2560 1440
Invoke-GpuCheck 'gpu-4k' 1 40 3840 2160
Invoke-GpuCheck 'gpu-resize' 1 40 -Resize
$log=Get-Content (Join-Path $artifacts 'gpu-resize-engine.log') -Raw
foreach($size in '640 x 400','960 x 540','1280 x 720'){if(!$log.Contains("GPU targets: $size")){throw "Missing GPU resize $size"}}
Invoke-GpuCheck 'gpu-fallback' 1 40 -Fail
$log=Get-Content (Join-Path $artifacts 'gpu-fallback-engine.log') -Raw
if(!$log.Contains('using CPU presentation')){throw 'GPU fallback was not reported'}
}
Invoke-GpuCheck 'gpu-xbrz' 1 0 -XBRZ
$filter=[TuinGpuCheck]::Filter([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-original-engine-frame.bmp')))
$filter|Set-Content (Join-Path $artifacts 'xbrz-comparison.txt');Write-Output $filter
Invoke-GpuCheck 'gpu-xbrz-strong' 1 0 -XBRZ -FilterMode 2
[TuinGpuCheck]::Filter([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-strong-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-strong-original-engine-frame.bmp')))
foreach($level in 3,4){
    $name="gpu-xbrz-${level}x"
    Invoke-GpuCheck $name 1 0 -XBRZ -FilterMode $level
    [TuinGpuCheck]::Filter([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts "$name-presented-frame.bmp")),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts "$name-original-engine-frame.bmp")))
    if((Get-Content (Join-Path $artifacts "$name-engine.log") -Raw) -notmatch "\(${level}x\)"){throw "Wrong xBRZ target scale $level"}
}
Invoke-GpuCheck 'gpu-xbrz-cycle' 1 0 -XBRZ -Cycle
[TuinGpuCheck]::Palette([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-cycle-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-cycle-presented-frame.bmp')))
$cycle=Get-Content (Join-Path $artifacts 'gpu-xbrz-cycle-engine.log') -Raw
foreach($level in 2,3,4){if($cycle -notmatch "\(${level}x\)"){throw "Missing live xBRZ level $level"}}
Invoke-GpuCheck 'gpu-xbrz-resize' 1 40 -Resize -XBRZ
Invoke-GpuCheck 'gpu-xbrz-fallback' 1 40 -Fail -XBRZ
Invoke-GpuCheck 'gpu-xbrz-off-again' 1 0
[TuinGpuCheck]::Palette([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-off-again-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-xbrz-off-again-presented-frame.bmp')))
Invoke-GpuCheck 'gpu-hq4x' 1 0 -HQ4X
[TuinGpuCheck]::Filter([IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-hq4x-presented-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-sharp-original-engine-frame.bmp')),[IO.File]::ReadAllBytes((Join-Path $artifacts 'gpu-hq4x-original-engine-frame.bmp')))
Invoke-GpuCheck 'gpu-hq4x-resize' 1 40 -Resize -HQ4X
Invoke-GpuCheck 'gpu-hq4x-fallback' 1 40 -Fail -HQ4X
if(!$FilterOnly){Write-Output 'GPU palette preservation, bloom, HUD, 1080p/1440p/4K, live resize, fallback, and mouse controls passed.'}
Write-Output 'xBRZ whole-image filtering, original render preservation, menu toggle/back, resize, fallback and Off restoration passed.'
