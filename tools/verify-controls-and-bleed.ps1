$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
$artifacts=Join-Path $taskRoot 'build/verification'
& (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name controls-actual -Scene redlight -Fixture 162 -GPU -Frames 4 -Width 1280 -Height 720 -CompactHUD -Weapon 3 -ControlAudit -Bloom 0 -RoomContrast 0
if((Get-Content (Join-Path $output 'control-light-check.txt') -Raw) -notmatch 'errors=0'){throw 'Actual switch toggle/spill check failed'}
foreach($file in 'control-light-check.csv','control-light-check.txt'){Copy-Item (Join-Path $output $file) $artifacts -Force}
$frames=Import-Csv (Join-Path $output 'emitter-frames.csv')
foreach($pair in @(@(162,163),@(166,167),@(168,169),@(170,171))){
    $red=$frames|Where-Object frame -eq $pair[0];$green=$frames|Where-Object frame -eq $pair[1]
    if(!$red -or !$green -or [double]$red.g -ge 0.6 -or [double]$green.g -lt 0.7){throw "Control color states failed: $pair"}
}
foreach($case in @(@('neon-bleed-before',$true),@('neon-bleed-after',$false))){
    & (Join-Path $PSScriptRoot 'benchmark-playable.ps1') -Name $case[0] -Scene redlight -Fixture 1009 -GPU -Frames 20 -Width 1280 -Height 720 -CompactHUD -Weapon 3 -Bloom 0 -RoomContrast 0 -ColorBleed 0 -OldBleed:$case[1]
}
Add-Type -TypeDefinition @'
using System;
public static class DukeBleedCheck {
 public static string Compare(byte[] before,byte[] after){
  int width=BitConverter.ToInt32(before,18),height=Math.Abs(BitConverter.ToInt32(before,22));
  int offset=BitConverter.ToInt32(before,10),changed=0,warm=0,hud=0;long sum=0;
  for(int y=0;y<height;y++)for(int x=0;x<width;x++){
   int p=offset+(y*width+x)*4;
   int r=after[p+2]-before[p+2],g=after[p+1]-before[p+1],b=after[p]-before[p];
   sum+=r*299+g*587+b*114;
   // Compact HUD leaves most of the lower band transparent to the world.
   // Check its opaque health/ammo panel interiors, not the world behind it.
   bool panel = y>=height*185/200 && y<height*195/200 &&
                ((x>=height*8/200 && x<height*22/200)||(x>=height*31/200 && x<height*45/200));
   if(r!=0||g!=0||b!=0){changed++;if(panel)hud++;}
   if(y<height*178/200&&r-g>3&&r-b>3)warm++;
  }
  if(changed<1000||warm<1000||hud!=0||sum<=0)throw new Exception("Bleed check failed: changed="+changed+" warm="+warm+" HUD="+hud+" luminance="+sum);
  return "changed_pixels="+changed+"\nstronger_red_tint_pixels="+warm+"\nhud_changed="+hud+"\nluminance_delta="+sum;
 }
}
'@
$before=[IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-bleed-before-presented-frame.bmp'))
$after=[IO.File]::ReadAllBytes((Join-Path $artifacts 'neon-bleed-after-presented-frame.bmp'))
$report=[DukeBleedCheck]::Compare($before,$after)
$report|Set-Content (Join-Path $artifacts 'control-bleed-check.txt');Write-Output $report
