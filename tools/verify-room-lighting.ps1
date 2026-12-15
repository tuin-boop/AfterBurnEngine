param([switch]$VerifyCache)
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
$artifacts=Join-Path $taskRoot 'build/verification'
foreach($case in @(@('bookstore-classic',0,0),@('bookstore-ambient',1,1),@('bookstore-lit',1,0))){
    $start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
    $start.UseShellExecute=$false;$start.CreateNoWindow=$true
    foreach($entry in @{
        TUINDUKE_VERIFY='lighting';TUINDUKE_TEST_SCENE='bookstore';TUINDUKE_TEST_FRAMES='20';
        TUINDUKE_TEST_LIGHTS=[string]$case[1];TUINDUKE_TEST_COLOR='1';TUINDUKE_TEST_BLOOM='0';
        TUINDUKE_TEST_MONSTERS='0';TUINDUKE_TEST_GPU='1';TUINDUKE_TEST_WIDTH='1280';TUINDUKE_TEST_HEIGHT='720';TUINDUKE_TEST_ROOM_CONTRAST='8'
    }.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
    if($case[2]){$start.EnvironmentVariables['TUINDUKE_TEST_AMBIENT_ONLY']='1'}
    if($VerifyCache){$start.EnvironmentVariables['TUINDUKE_VERIFY_VISIBILITY_CACHE']='1';$start.EnvironmentVariables['TUINDUKE_VERIFY_LIGHT_FIELD']='1'}
    $process=[Diagnostics.Process]::Start($start)
    if(!$process.WaitForExit(45000)){$process.Kill();throw "$($case[0]) timed out"}
    if($process.ExitCode -ne 0){throw "$($case[0]) failed ($($process.ExitCode))"}
    foreach($file in 'original-engine-frame.bmp','presented-frame.bmp','engine.log','playable-smoke.txt'){
        Copy-Item -LiteralPath (Join-Path $output $file) -Destination (Join-Path $artifacts "$($case[0])-$file") -Force
    }
    Write-Output "Completed $($case[0])."
}
Add-Type -TypeDefinition @'
using System;
public static class TuinRoomLighting {
 public static string Compare(byte[] a,byte[] b,bool darken){
  int w=BitConverter.ToInt32(a,18),h=Math.Abs(BitConverter.ToInt32(a,22));
  int sa=BitConverter.ToInt32(a,10),sb=BitConverter.ToInt32(b,10),bright=0,dark=0,hud=0;long sum=0;
  for(int y=0;y<h;y++)for(int x=0;x<w;x++){
   int p=sa+(y*w+x)*4,q=sb+(y*w+x)*4;
   int d=(b[q]-a[p])*114+(b[q+1]-a[p+1])*587+(b[q+2]-a[p+2])*299;
   sum+=d;if(d>0)bright++;if(d<0)dark++;if(d!=0&&y>=h*5/6)hud++;
  }
  if(hud!=0)throw new Exception("Lighting changed the HUD");
  if(darken?(dark<1000||sum>=0):(bright<1000||sum<=0))throw new Exception("Room illumination did not change as expected");
  return "brighter_pixels="+bright+"\ndarker_pixels="+dark+"\nhud_changed="+hud+"\nluminance_delta="+sum;
 }
}
'@
$classic=[IO.File]::ReadAllBytes((Join-Path $artifacts 'bookstore-classic-presented-frame.bmp'))
$ambient=[IO.File]::ReadAllBytes((Join-Path $artifacts 'bookstore-ambient-presented-frame.bmp'))
$lit=[IO.File]::ReadAllBytes((Join-Path $artifacts 'bookstore-lit-presented-frame.bmp'))
$report="Indoor ambient reduction:`n$([TuinRoomLighting]::Compare($classic,$ambient,$true))`n`nSurface illumination with BLOOM DISABLED:`n$([TuinRoomLighting]::Compare($ambient,$lit,$false))"
$report|Set-Content (Join-Path $artifacts 'bookstore-lighting-check.txt');Write-Output $report
