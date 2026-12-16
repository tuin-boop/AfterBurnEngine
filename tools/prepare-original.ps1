$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$generated = Join-Path $taskRoot 'build\playable\src'
New-Item -ItemType Directory -Force -Path $generated | Out-Null
Get-ChildItem -LiteralPath (Join-Path $taskRoot 'upstream-original\source') -File |
    Where-Object { $_.Extension -in '.C','.H' } |
    ForEach-Object { Copy-Item -LiteralPath $_.FullName -Destination $generated -Force }
foreach ($file in 'ENGINE.C','CACHE1D.C','A.ASM','MMULTI.C') {
    Copy-Item -LiteralPath (Join-Path $taskRoot "engine\$file") -Destination $generated -Force
}
# Hooks below use the original Windows line endings, including on fresh clones.
Get-ChildItem -LiteralPath $generated -File | Where-Object { $_.Extension -in '.C','.H','.ASM' } | ForEach-Object {
    $code=(Get-Content -LiteralPath $_.FullName -Raw) -replace '\r?\n',"`r`n"
    if($_.Name -in 'ENGINE.C','CACHE1D.C','MMULTI.C'){$code="// This file has been modified from Ken Silverman's original release`r`n"+$code}
    if($_.Name -eq 'A.ASM'){$code="; This file has been modified from Ken Silverman's original release`r`n"+$code}
    Set-Content -LiteralPath $_.FullName -Value $code -Encoding Ascii -NoNewline
}
$assembly = Get-Content -LiteralPath (Join-Path $generated 'A.ASM') -Raw
$assembly = $assembly.Replace('.8087',".8087`r`n.model flat")
$assembly = $assembly.Replace('ASSUME cs:CODE,ds:CODE','ASSUME cs:FLAT,ds:FLAT')
$assembly = $assembly.Replace('mov byte ptr [hxsiz4+2], al',"mov byte ptr [hxsiz4+2], al`r`n    mov byte ptr [td_hxsiz+2], al")
$assembly = $assembly.Replace('mov byte ptr [hysiz4+3], bl',"mov byte ptr [hysiz4+3], bl`r`n    mov byte ptr [td_hysiz+3], bl")
$assembly = $assembly.Replace('mov dword ptr [hoffs8+2], ecx',"mov dword ptr [hoffs8+2], ecx`r`n    mov dword ptr [td_hoffs+3], ecx")
$directSpan=@'
; Palette stays in EBX: no instruction rewriting for each colored span.
ALIGN 16
PUBLIC td_hlineasm4_
td_hlineasm4_:
    push ebp
    lea ebp,[eax+1]
td_hloop:
    mov eax,esi
td_hxsiz: shr eax,26
td_hysiz: shld eax,edx,6
td_hoffs: movzx ecx,byte ptr [eax+88888888h]
    mov cl,byte ptr [ecx+ebx]
    sub esi,_asm1
    sub edx,_asm2
    mov byte ptr [edi],cl
    dec edi
    dec ebp
    jnz td_hloop
    pop ebp
    ret

'@
$bloodSpans=''
foreach($format in '55','66','33','54'){
 $xb=[int]::Parse($format.Substring(0,1));$yb=[int]::Parse($format.Substring(1,1));$shift=32-$xb;$label="td_blood_mask_$format"
 $bloodSpans+=@"

ALIGN 16
PUBLIC ${label}_
${label}_:
    push ebp
    mov ebp,eax
${label}_loop:
    mov eax,esi
    shr eax,$shift
    shld eax,edx,$yb
    movzx eax,byte ptr [ecx+eax]
    cmp al,255
    je ${label}_skip
    mov al,byte ptr [ebx+eax]
    mov byte ptr [edi],al
${label}_skip:
    add esi,_asm1
    add edx,_asm2
    inc edi
    dec ebp
    jnz ${label}_loop
    pop ebp
    ret

"@
}
$assembly=$assembly.Replace('CODE ENDS',$directSpan+"`r`n"+$bloodSpans+"`r`nCODE ENDS")
Set-Content -LiteralPath (Join-Path $generated 'A.ASM') -Value $assembly -Encoding Ascii
function Replace-Function([string]$code,[string]$name,[string]$replacement) {
    $pattern = '(?ms)^[^\r\n;{}]*\b' + [regex]::Escape($name) + '\s*\([^;{}]*?\)\s*\r?\n\{.*?^\}'
    $matches = [regex]::Matches($code,$pattern)
    if ($matches.Count -ne 1) { throw "Expected one function $name, got $($matches.Count)." }
    return [regex]::Replace($code,$pattern,[System.Text.RegularExpressions.MatchEvaluator]{param($match) $replacement})
}
function Remove-Pragma([string]$code,[string]$name) {
    $lines = $code -split '\r?\n'
    $result = [System.Collections.Generic.List[string]]::new()
    for ($i=0; $i -lt $lines.Count; $i++) {
        if ($lines[$i] -match ('^#pragma aux ' + [regex]::Escape($name) + '(\s|=)')) {
            while ($lines[$i].TrimEnd().EndsWith('\')) { $i++ }
        } else { $result.Add($lines[$i]) }
    }
    return $result -join "`r`n"
}
$pragmas = Get-Content -LiteralPath (Join-Path $generated 'PRAGMAS.H') -Raw
foreach ($name in 'setvmode','kinp','koutp','koutpw','limitrate','int5','setupmouse','readmousexy','readmousebstatus') { $pragmas = Remove-Pragma $pragmas $name }
$pragmas = '#include "platform.h"' + "`r`n" + $pragmas
Set-Content -LiteralPath (Join-Path $generated 'PRAGMAS.H') -Value $pragmas -Encoding Ascii
$dukeHeader = Get-Content -LiteralPath (Join-Path $generated 'DUKE3D.H') -Raw
$dukeHeader = $dukeHeader.Replace('#include "function.h"',"#define sound td_duke_sound`r`n#include `"function.h`"")
Set-Content -LiteralPath (Join-Path $generated 'DUKE3D.H') -Value $dukeHeader -Encoding Ascii
$buildHeader = Get-Content -LiteralPath (Join-Path $generated 'BUILD.H') -Raw
$buildHeader = $buildHeader.Replace('#define MAXXDIM 1600','#define MAXXDIM 3840').Replace('#define MAXYDIM 1200','#define MAXYDIM 2160')
Set-Content -LiteralPath (Join-Path $generated 'BUILD.H') -Value $buildHeader -Encoding Ascii
$functions = Get-Content -LiteralPath (Join-Path $generated 'FUNCT.H') -Raw
$functions = $functions.Replace('TestCallBack(long num)','TestCallBack(unsigned long num)')
Set-Content -LiteralPath (Join-Path $generated 'FUNCT.H') -Value $functions -Encoding Ascii
$sounds = Get-Content -LiteralPath (Join-Path $generated 'SOUNDS.C') -Raw
$sounds = $sounds.Replace('TestCallBack(long num)','TestCallBack(unsigned long num)')
$sounds = $sounds.Replace('    MUSIC_PlaySong( MusicPtr, MUSIC_LoopSong );',"    td_music_set_length(l);`r`n    MUSIC_PlaySong( MusicPtr, MUSIC_LoopSong );")
$sounds = $sounds.Replace('if(num < 0)','if((long)num < 0)')
Set-Content -LiteralPath (Join-Path $generated 'SOUNDS.C') -Value $sounds -Encoding Ascii
$cache = Get-Content -LiteralPath (Join-Path $generated 'CACHE1D.C') -Raw
$cache = $cache.Replace('open(filename,O_BINARY|O_RDWR,S_IREAD)','open(filename,O_BINARY|O_RDONLY,S_IREAD)')
Set-Content -LiteralPath (Join-Path $generated 'CACHE1D.C') -Value $cache -Encoding Ascii
$rts = Get-Content -LiteralPath (Join-Path $generated 'RTS.C') -Raw
$rts = $rts.Replace('SafeRealloc(&lumpinfo','SafeRealloc((void **)&lumpinfo')
Set-Content -LiteralPath (Join-Path $generated 'RTS.C') -Value $rts -Encoding Ascii

$engine = Get-Content -LiteralPath (Join-Path $generated 'ENGINE.C') -Raw
$engine = $engine.Replace('#include "ves2.h"','#include "video.h"')
$engine = $engine.Replace('long dommxoverlay = 1;','long dommxoverlay = 0;')
# shoffs is a signed 32-bit fixed-point accumulator. Its arithmetic >>15 can
# address -65536..65535, plus a screen row. The old 2048-row table overwrote
# picsiz at modern resolutions/steep ledges. Bias storage only; keep all math.
$engine=$engine.Replace('long slopalookup[2048];','long slopalookup[131072+MAXYDIM+16];')
$engine=$engine.Replace('&slopalookup[y1+(shoffs>>15)]','&slopalookup[65540+y1+(shoffs>>15)]').Replace('&slopalookup[y2+(shoffs>>15)]','&slopalookup[65540+y2+(shoffs>>15)]')
$engine=$engine.Replace('nptr2 = (long *)&slopalookup[65540+y2+(shoffs>>15)];','nptr2 = (long *)&slopalookup[65540+y2+(shoffs>>15)]; if(td_verifying)td_slope_bounds_audit(y1+(shoffs>>15),y2+(shoffs>>15));')
# The old fixed-point reciprocal overflows for a one-unit distance at 2048+
# columns. Saturate only that unrepresentable near-distance table entry.
$engine = $engine.Replace('distrecip[i] = divscale20(xdimen,i);','distrecip[i] = (xdimen>2047L*i)?0x7fffffff:divscale20(xdimen,i);')
$engine = $engine.Replace('globalang = (daang&2047);','globalang = (daang&2047); td_light_view();')
$visibilityHook='globalvisibility = mulscale16(visibility,i);'
if(-not $engine.Contains($visibilityHook)){throw 'Original world distance visibility hook not found'}
$engine=$engine.Replace($visibilityHook,'globalvisibility = mulscale16(td_world_visibility(visibility,dacursectnum),i);')
$engine = $engine.Replace('static long setviewcnt = 0;', '')
$engine = "static long setviewcnt = 0;`r`n"+$engine
$drawSignature="drawrooms(long daposx, long daposy, long daposz,`r`n"+"`t`t`t short daang, long dahoriz, short dacursectnum)"
$drawStart=$engine.IndexOf('drawrooms(long daposx, long daposy, long daposz,')
if($drawStart -lt 0){throw 'Original drawrooms not found'}
$engine=$engine.Remove($drawStart,9).Insert($drawStart,'td_classic_drawrooms')
$drawWrapper=@'
int td_classic_drawrooms(long,long,long,short,long,short);
drawrooms(long x,long y,long z,short angle,long horizon,short sector)
{
    if(!setviewcnt)td_world_begin(frameplace,bytesperline,xdim,ydim);
    if(!setviewcnt)td_light_batch_begin(x,y,z,angle,horizon,sector,xdimen,ydimen);
    td_profile_scope(0,1);td_classic_drawrooms(x,y,z,angle,horizon,sector);td_profile_scope(0,0);
    td_light_batch_end();
    if(!setviewcnt){td_profile_scope(1,1);td_world_end();td_profile_scope(1,0);}
    td_light_batch_done();
}
'@
$engine=$engine.Insert($drawStart,$drawWrapper+"`r`n")
$engine = $engine.Replace('totalclocklock = totalclock;','totalclocklock = td_lighting_clock;')
$engine = $engine.Replace('extern long hlineasm4(long,long,long,long,long,long);',"extern long td_hlineasm4(long,long,long,long,long);`r`n#pragma aux td_hlineasm4 parm [eax][ebx][edx][esi][edi] modify [eax ebx ecx edx esi edi];`r`nextern long hlineasm4(long,long,long,long,long,long);")
$engine = $engine.Replace('if ((unsigned)tilenume >= (unsigned)MAXTILES) return;', 'if ((unsigned)tilenume >= (unsigned)MAXTILES) return; if(td_asset_tile(tilenume))return;')
$engine = $engine.Replace('artfilplc = tilefileoffs[tilenume]+dasiz;', 'artfilplc = tilefileoffs[tilenume]+dasiz; td_texture_invalidate(tilenume); td_refresh_screen(tilenume);')
$engine = $engine.Replace('if (palookup[sec->ceilingpal] != globalpalwritten)','globalpal = sec->ceilingpal; if (palookup[sec->ceilingpal] != globalpalwritten)').Replace('if (palookup[sec->floorpal] != globalpalwritten)','globalpal = sec->floorpal; if (palookup[sec->floorpal] != globalpalwritten)')
$engine = $engine.Replace('setaspect(65536L,(long)divscale16(ydim*320L,xdim*200L));','setaspect(65536L,(long)divscale16(ydim*320L,xdim*200L)); td_widescreen_aspect();')
$engine = $engine.Replace('x = xdimenscale;','x = td_ui_scale(xdimen);').Replace('x = scale(xdim,yxaspect,320);','x = td_ui_scale(xdim);')
$engine = $engine.Replace('scale(sx-(320<<15),xdimen,320)','scale(sx-(320<<15),td_ui_width(xdimen),320)').Replace('scale(sx-(320<<15),xdim,320)','scale(sx-(320<<15),td_ui_width(xdim),320)')
$engine = $engine.Replace('wallnum = thewall[z]; wal = &wall[wallnum];',"wallnum = thewall[z]; wal = &wall[wallnum];`r`n        td_render_wall=wallnum; td_render_sector=sectnum;")
$engine = $engine.Replace('globalshade = (long)sec->ceilingshade;',"globalshade = td_ambient_shade(sec->ceilingshade,sec->ceilingpicnum,sectnum); td_render_sector=sectnum; td_render_ceiling=1;")
$engine = $engine.Replace('globalshade = (long)sec->floorshade;',"globalshade = td_ambient_shade(sec->floorshade,sec->floorpicnum,sectnum); td_render_sector=sectnum; td_render_ceiling=0;")
$engine = $engine.Replace('globalshade = sec->ceilingshade;', 'globalshade = td_ambient_shade(sec->ceilingshade,sec->ceilingpicnum,sectnum); td_render_sector=sectnum; td_render_ceiling=1;')
$engine = $engine.Replace('globalshade = sec->floorshade;', 'globalshade = td_ambient_shade(sec->floorshade,sec->floorpicnum,sectnum); td_render_sector=sectnum; td_render_ceiling=0;')
# The parallax sky is an infinite background, not the last wall visited by
# drawalls. Retain its own sector/plane while suppressing wall/flashlight spill.
$skySignature='parascan (long dax1, long dax2, long sectnum, char dastat, long bunch)'
if(-not $engine.Contains($skySignature)){throw 'Original parallax scan not found'}
$engine=$engine.Replace($skySignature,@'
td_native_parascan(long,long,long,char,long);
parascan(long dax1,long dax2,long sectnum,char dastat,long bunch)
{
    long saved_wall=td_render_wall,saved_sector=td_render_sector,saved_plane=td_render_ceiling;
    if(td_verifying&&getenv("TUINDUKE_TEST_LEGACY_SKY_LIGHTING")){td_native_parascan(dax1,dax2,sectnum,dastat,bunch);return;}
    td_render_wall=-1;td_render_sector=sectnum;td_render_ceiling=(dastat==0);
    td_native_parascan(dax1,dax2,sectnum,dastat,bunch);
    td_render_wall=saved_wall;td_render_sector=saved_sector;td_render_ceiling=saved_plane;
}
td_native_parascan (long dax1, long dax2, long sectnum, char dastat, long bunch)
'@)
$engine = $engine.Replace('slopevlin(ylookup[y2]+x+frameoffset,krecipasm(asm3>>3),(long)nptr2,y2-y1+1,globalx1,globaly1);', '{TDWorldSlope ds;ds.destination=ylookup[y1]+x+frameoffset;ds.x=x;ds.top=y1;ds.bottom=y2;ds.original=(long)nptr1;ds.pal=globalpal;ds.tile=globalpicnum;ds.z=asm3;ds.reciprocal=krecipasm(asm3>>3);ds.x1=globalx1;ds.y1=globaly1;ds.x3=globalx3;ds.y3=globaly3;ds.bits=((long)(picsiz[globalpicnum]&15))+(((long)(picsiz[globalpicnum]>>4))<<8);ds.dz=*(float *)&asm2;ds.stride=ylookup[1];if(!td_draw_slope(&ds)){slopevlin(ylookup[y2]+x+frameoffset,ds.reciprocal,td_slope_palettes(x,y1,y2,(long)nptr1,globalpal),y2-y1+1,globalx1,globaly1);td_world_capture(ds.destination,ylookup[1],y2-y1+1,1);}}')
$engine = $engine.Replace('globalshade = tspr->shade;','td_profile_scope(10,1);globalshade = td_sprite_shade(tspr->shade,tspr->x,tspr->y,(tspr->cstat&(128|32))?tspr->z:tspr->z-(long)tilesizy[tspr->picnum]*tspr->yrepeat*2,tspr->sectnum,tspr->picnum); td_profile_scope(10,0);td_profile_scope(11,1);globalpal=td_sprite_color_palette(globalpal,td_sprite_ambient(),globalshade);td_profile_scope(11,0);')
# Keep the original voxel rasterizer, extending only its model index and bounds.
$engine=$engine.Replace('static short smost[MAXYSAVES], smostcnt;', 'static short smost[MAXYSAVES]; static long smostcnt;').Replace('static short smoststart[MAXWALLSB];','static long smoststart[MAXWALLSB];')
$engine=$engine.Replace('#define MAXVOXELS 512','#define MAXVOXELS 2048').Replace('#define MAXXSIZ 128','#define MAXXSIZ 256').Replace('#define MAXYSIZ 128','#define MAXYSIZ 256').Replace('#define MAXZSIZ 200','#define MAXZSIZ 256')
$engine=$engine.Replace('long daxscale, long dayscale, char daindex,','long daxscale, long dayscale, long daindex,').Replace('signed char dashade, char dapal, long *daumost','long dashade, long dapal, long *daumost')
$engine=$engine.Replace('long dashade, long dapal, long *daumost, long *dadmost)','long dashade, long dapal, long *daumost, long *dadmost, long td_floor_rotation)')
$voxelStart=$engine.IndexOf('drawsprite (long snum)')
$voxelEnd=$engine.IndexOf('drawvox(long dasprx',$voxelStart)
if($voxelStart -lt 0 -or $voxelEnd -lt 0){throw 'Original sprite/voxel renderer not found'}
$spriteCode=$engine.Substring($voxelStart,$voxelEnd-$voxelStart)
$spriteCode=$spriteCode.Replace('spritetype *tspr;','spritetype *tspr; spritetype td_voxel_sprite; long td_voxel_id,td_voxel_floor=0;')
# Voxel silhouettes must use each slab's depth rather than the actor origin.
$voxelMaskStart=$spriteCode.IndexOf('else if ((cstat&48) == 48)')
$voxelMaskLoop=$spriteCode.IndexOf('for(i=smostwallcnt-1;i>=0;i--)',$voxelMaskStart)
$voxelMaskEnd=$spriteCode.IndexOf('if (lwall[rx] >= swall[rx])',$voxelMaskLoop)
if($voxelMaskLoop -lt 0 -or $voxelMaskEnd -lt 0){throw 'Voxel geometry clipping hook missing'}
$spriteCode=$spriteCode.Remove($voxelMaskLoop,$voxelMaskEnd-$voxelMaskLoop)
$floorMaskStart=$spriteCode.IndexOf('else if ((cstat&48) == 32)')
$floorMaskLoop=$spriteCode.IndexOf('for(i=smostwallcnt-1;i>=0;i--)',$floorMaskStart)
$floorMaskEnd=$spriteCode.IndexOf('//sprite',$floorMaskLoop)
if($floorMaskLoop -lt 0 -or $floorMaskEnd -lt 0){throw 'Floor decal geometry clipping hook missing'}
$spriteCode=$spriteCode.Insert($floorMaskEnd,"}`r`n        ").Insert($floorMaskLoop,"if(!td_floor_blood(tspr)){`r`n        ")
$spriteCode=$spriteCode.Replace('if (cstat&2)','if ((cstat&2) && !(td_blood_fast_spans&&tilenum>=6040&&tilenum<=6102))')
$voxelHook='yoff = (long)((signed char)((picanm[tilenum]>>16)&255))+((long)tspr->yoffset);'
if(-not $spriteCode.Contains($voxelHook)){throw 'Voxel sprite hook not found'}
$spriteCode=$spriteCode.Replace($voxelHook,$voxelHook+"`r`n    td_voxel_floor=td_voxel_transform(tspr,tilenum); td_voxel_id=td_voxel_prepare(tspr,&td_voxel_sprite,tilenum); if(td_voxel_id>=0){tspr=&td_voxel_sprite;cstat=tspr->cstat;tilenum=(short)td_voxel_id;}else td_voxel_floor=0;")
$spriteCode=$spriteCode.Replace('mulscale6(longptr[5],(long)tspr->yrepeat)','mulscale6((td_voxel_floor&32)?(longptr[2]<<7):((td_voxel_floor&4)?(longptr[2]<<8)-longptr[5]:((td_voxel_floor&1)?(longptr[1]<<7):longptr[5])),(long)tspr->yrepeat)')
$voxelOffsetHook='yoff = (long)((signed char)((picanm[sprite[tspr->owner].picnum]>>16)&255))+((long)tspr->yoffset);'
if(-not $spriteCode.Contains($voxelOffsetHook)){throw 'Voxel ART vertical offset hook missing'}
$spriteCode=$spriteCode.Replace($voxelOffsetHook,'yoff = ((td_voxel_floor&32)?0:(long)((signed char)((picanm[sprite[tspr->owner].picnum]>>16)&255)))+((long)tspr->yoffset);')
$spriteCode=$spriteCode.Replace('tilenum,tspr->shade,tspr->pal,lwall,swall);','(long)tilenum,globalshade,globalpal,lwall,swall,td_voxel_floor);')
$bloodShiftHook=@'
    if(!(td_blood_fast_spans&&globalpicnum>=6040&&globalpicnum<=6102)){
        if ((cstat&2) == 0) msethlineshift(x,y); else tsethlineshift(x,y);
    }
'@
$spriteCode=$spriteCode.Replace("if ((cstat&2) == 0)`r`n`t`t`tmsethlineshift(x,y);`r`n`t`telse`r`n`t`t`ttsethlineshift(x,y);",$bloodShiftHook)
$engine=$engine.Remove($voxelStart,$voxelEnd-$voxelStart).Insert($voxelStart,$spriteCode)
$engine=$engine.Replace('daxscale = mulscale16(daxscale,xyaspect);','if(!(td_floor_rotation&16)) daxscale = mulscale16(daxscale,xyaspect);')
$engine=$engine.Replace('if ((ny <= nytooclose) || (ny >= nytoofar)) continue;','if(ny<=nytooclose)continue; if(ny>=nytoofar){if(td_verifying)td_voxel_far_rejected++;continue;}')
$engine=$engine.Replace('nytoofar = 16384*16384-1048576;', 'nytoofar = 2146435072L; /* Signed coordinate safety margin, not reciprocal table size. */')
foreach($voxelDepth in 'ny+y1','ny+y2','ny-yoff','ny+yoff'){
    $engine=$engine.Replace("distrecip[($voxelDepth)>>14]","td_voxel_recip($voxelDepth)")
}
$engine=$engine.Replace('j *= min(daxscale,dayscale); j >>= 6;  //New hacks (for sized-down voxels)',"j *= min(daxscale,dayscale); j >>= 6;`r`n    /* Preserve source detail according to the current projected pixel size. */`r`n    j = scale(j,max(65536L,mulscale16(xdimenscale,viewingrangerecip)),65536L);")
$engine=$engine.Replace('davoxptr = (char *)voxoff[daindex][i]; if (!davoxptr) return;',"if(td_verifying&&i>=0&&i<5)td_voxel_mips[i]++;`r`n    davoxptr = (char *)voxoff[daindex][i]; if (!davoxptr) return;")
$engine=$engine.Replace('long yoff, xs, ys, xe, ye, xi, yi, cbackx, cbacky, dagxinc, dagyinc;', 'long yoff, xs, ys, xe, ye, xi, yi, cbackx, cbacky, dagxinc, dagyinc; long td_x,td_end,td_top,td_bottom,td_plc;')
$engine=$engine.Replace('long td_x,td_end,td_top,td_bottom,td_plc;','long td_x,td_end,td_top,td_bottom,td_plc,td_ceiling,td_floor,td_volume_top,td_volume_bottom,td_slab_top,td_slab_bottom;')
$slabWorldHook='j = (voxptr[0]<<15)-syoff;'
if(-not $engine.Contains($slabWorldHook)){throw 'Voxel slab world-volume hook missing'}
$engine=$engine.Replace($slabWorldHook,@'
                    if(td_floor!=0x7fffffff||td_ceiling!=(-2147483647L-1)){
                    td_slab_top=dasprz+mulscale14(((long)voxptr[0]<<8)-dazpivot,odayscale);
                    td_slab_bottom=td_slab_top+mulscale14((long)voxptr[1]<<8,odayscale);
                    if(td_slab_top>=td_floor||td_slab_bottom<=td_ceiling){if(td_verifying)td_volume_slab_rejects++;continue;}
                    }
                    j = (voxptr[0]<<15)-syoff;
'@)
$volumeOriginHook='sprsinang = mulscale14(daxscale,sprsinang);'
if(-not $engine.Contains($volumeOriginHook)){throw 'Voxel volume transform hook missing'}
$engine=$engine.Replace($volumeOriginHook,$volumeOriginHook+"`r`n    td_voxel_volume_begin(dasprx,daspry,daxpivot,daypivot,sprcosang,sprsinang,daxsiz,daysiz,dasprz-mulscale14(dazpivot,odayscale),dasprz+mulscale14((dazsiz<<8)-dazpivot,odayscale));")
$voxelBoundsHook='l1 = td_voxel_recip(ny-yoff);'
if(-not $engine.Contains($voxelBoundsHook)){throw 'Voxel column depth bounds hook missing'}
$volumeColumnHook=@'
                if(!td_voxel_volume_column(x,y,&td_ceiling,&td_floor))continue;
                td_volume_top=td_ceiling==(-2147483647L-1)?0:globalhoriz+mulscale32(td_voxel_recip(ny),divscale21(td_ceiling-globalposz,odayscale));
                td_volume_bottom=td_floor==0x7fffffff?ydimen:globalhoriz+mulscale32(td_voxel_recip(ny),divscale21(td_floor-globalposz,odayscale))+1;
                td_voxel_column_bounds(lx,rx,(double)ny*viewingrange/((double)dayscalerecip*64.0));
'@
$engine=$engine.Replace($voxelBoundsHook,$volumeColumnHook+"`r`n                "+$voxelBoundsHook)
$slabStart=$engine.IndexOf('if (voxptr[1] == 1)')
$slabDraw=$engine.IndexOf('drawslab(rx,yplc,z2,yinc,(long)&voxptr[3],ylookup[z1]+lx+frameoffset);',$slabStart)
if($slabStart -lt 0 -or $slabDraw -lt 0){throw 'Voxel slab clipping hook missing'}
$slabEnd=$slabDraw+'drawslab(rx,yplc,z2,yinc,(long)&voxptr[3],ylookup[z1]+lx+frameoffset);'.Length
$slabClip=@'
                    if(z2<=z1)continue;
                    if(voxptr[1]==1)yinc=0;
                    else if(z2-z1>=1024)yinc=divscale16(voxptr[1],z2-z1);
                    else yinc=(lowrecip[z2-z1]*voxptr[1]>>8);
                    for(td_x=lx;td_x<lx+rx;td_x=td_end){
                        td_top=max(z1,max(td_voxel_top[td_x],td_volume_top));td_bottom=min(z2,min(td_voxel_bottom[td_x],td_volume_bottom));
                        for(td_end=td_x+1;td_end<lx+rx;td_end++)
                            if(max(z1,max(td_voxel_top[td_end],td_volume_top))!=td_top||min(z2,min(td_voxel_bottom[td_end],td_volume_bottom))!=td_bottom)break;
                        if(td_verifying)td_occlusion_voxel_pixels+=(td_end-td_x)*((z2-z1)-max(0,td_bottom-td_top));
                        if(td_bottom<=td_top)continue;
                        td_plc=yinc*(td_top-z1);
                        drawslab(td_end-td_x,td_plc,td_bottom-td_top,yinc,(long)&voxptr[3],ylookup[td_top]+td_x+frameoffset);
                    }
'@
$engine=$engine.Remove($slabStart,$slabEnd-$slabStart).Insert($slabStart,$slabClip)
$engine=$engine.Replace('char *voxptr, *voxend, *davoxptr, oand, oand16, oand32;','char *voxptr, *voxend, *davoxptr, oand, oand16, oand32; unsigned char td_floor_column[1024];')
$engine=$engine.Replace('daxpivot = longptr[3]; daypivot = longptr[4]; dazpivot = longptr[5];',"daxpivot = longptr[3]; daypivot = longptr[4]; dazpivot = longptr[5];`r`n    if(td_floor_rotation&1){daysiz=longptr[2];dazsiz=longptr[1];daypivot=(daysiz<<8)-longptr[5];dazpivot=(((long *)voxoff[daindex][0])[1]<<7)>>i;}`r`n    if(td_floor_rotation&2)daxpivot=(daxsiz<<8)-daxpivot;`r`n    if(td_floor_rotation&8)daypivot=(daysiz<<8)-daypivot;`r`n    if(td_floor_rotation&4)dazpivot=(dazsiz<<8)-dazpivot;")
$columnOriginal="voxptr = (char *)(shortptr[y]+slabxoffs);`r`n`t`t`t`tvoxend = (char *)(shortptr[y+1]+slabxoffs);"
if(-not $engine.Contains($columnOriginal)){throw 'Original voxel column reader not found'}
$engine=$engine.Replace($columnOriginal,"if(td_floor_rotation&15){voxptr=(char *)td_floor_column;voxend=voxptr+td_voxel_column(davoxptr-24,x,y,td_floor_column,td_floor_rotation);}else{`r`n                "+$columnOriginal+'}')
$engine = Replace-Function $engine 'hline' @'
hline(long xr,long yp)
{
    long xl,r,s,left,right,offset,ambient,row,lit,vis,count,xb,yb;
    unsigned long u,v;unsigned char *texture,*destination,*lookup,*filtered;TDFlatSpan span;
    xl=lastx[yp];if(xl>xr)return;
    r=horizlookup2[yp-globalhoriz+horizycent];
    asm1=globalx1*r;asm2=globaly2*r;
    lit=td_surface_lights(td_render_sector,td_render_ceiling);vis=(long)mulscale16(r,globvis);
    ambient=getpalookup(vis,globalshade);xb=picsiz[globalpicnum]&15;yb=picsiz[globalpicnum]>>4;texture=(unsigned char *)globalbufplc;
    filtered=td_texture_get(globalpicnum,1);
    if(lit||filtered||td_light_deferred()||td_world_active()){
        span.left=xl;span.right=xr;span.y=yp;span.u=globaly1*r+globalxpanning;span.v=globalx2*r+globalypanning;
        span.du=asm1;span.dv=asm2;span.pal=globalpal;span.ambient=ambient;span.shade=globalshade;span.visibility=vis;
        span.xbits=xb+(filtered?2:0);span.ybits=yb+(filtered?2:0);span.texture=filtered?filtered:texture;span.destination=(unsigned char *)(ylookup[yp]+xr+frameoffset);span.lit=lit;span.tile=globalpicnum;span.texture_scale=filtered?4:1;
        if(td_draw_flat_span(&span))return;
    }
    for(right=xr;right>=xl;right=left-1) {
        left=lit?max(xl,right-7):xl;offset=xr-right;
        s=getpalookup(vis,globalshade-td_flat_light((left+right)/2,yp));
        row=td_color_lookup(globalpal,ambient,s);
        if(!lit){setpalookupaddress((char *)row);hlineasm4(right-left,0L,0L,globalx2*r+globalypanning-asm2*offset,globaly1*r+globalxpanning-asm1*offset,ylookup[yp]+right+frameoffset);}
        else{
            u=globaly1*r+globalxpanning-asm1*offset;v=globalx2*r+globalypanning-asm2*offset;
            td_hlineasm4(right-left,row,v,u,ylookup[yp]+right+frameoffset);
        }
    }
    if(!lit)setpalookupaddress(globalpalwritten);
}
'@
# Retain original assembly drawing, sampling light for small vertical blocks.
$litWall = @'
extern long td_lwall4[MAXXDIM];
td_flush_wall_columns(TDWallColumn *columns,long *rawbuf,int count)
{
    int i;long y,length,light,shade,row;unsigned long v;TDWallColumn *c;
    if(td_draw_wall_columns(columns,count))return;
    /* Original assembly fallback for builds without the modern module. */
    for(i=0;i<count;i++){
        c=&columns[i];v=c->v;
        for(y=c->top;y<c->bottom;y+=length){
            length=min(8,c->bottom-y);light=td_wall_light(c->x,y+length/2);
            shade=getpalookup(c->visibility,c->shade-light);row=td_color_lookup(c->pal,c->ambient,shade);
            v=vlineasm1(c->increment,row,length-1,v,rawbuf[i],(long)c->destination+(y-c->top)*c->stride);
        }
    }
}
td_lit_wallscan(long x1,long x2,short *uwal,short *dwal,long *swal,long *lwal)
{
    long x,y1,y2,y,length,index,vinc,v,buf,shade,tsizx,tsizy,xnice,ynice,vis,ambient,row,baseShade,hdx,hdh,hdw;unsigned char *filtered;TDWallColumn columns[8],*column;long rawbuf[8];int count=0,batch_size,lit;
    tsizx=tilesizx[globalpicnum];tsizy=tilesizy[globalpicnum];setgotpic(globalpicnum);
    if(tsizx<=0||tsizy<=0)return;
    if(!waloff[globalpicnum])loadtile(globalpicnum);
    xnice=(pow2long[picsiz[globalpicnum]&15]==tsizx);if(xnice)tsizx--;
    ynice=(pow2long[picsiz[globalpicnum]>>4]==tsizy);if(ynice)tsizy=(picsiz[globalpicnum]>>4);
    filtered=td_texture_get(globalpicnum,1);hdw=tilesizx[globalpicnum]*4;hdh=tilesizy[globalpicnum]*4;
    setupvlineasm(globalshiftval);
    baseShade=td_render_wall<0?globalshade:td_ambient_shade(globalshade,globalpicnum,td_render_sector);
    lit=td_wall_lights(td_render_wall,td_render_sector);batch_size=td_wall_batch_size();
    for(x=x1;x<=x2;x++) {
        y1=max(uwal[x],umost[x]);y2=min(dwal[x],dmost[x]);if(y2<=y1)continue;
        column=&columns[count];column->lit=lit;
        index=lwal[x]+globalxpanning;
        if(index>=tsizx){if(!xnice)index%=tsizx;else index&=tsizx;}
        if(!ynice)index*=tsizy;else index<<=tsizy;
        buf=index+waloff[globalpicnum];vinc=swal[x]*globalyscale;v=globalzd+vinc*(y1-globalhoriz+1);
        vis=mulscale16(swal[x],globvis);
        column->x=x;column->top=y1;column->bottom=y2;column->v=v;column->increment=vinc;column->pal=globalpal;
        column->ambient=getpalookup(vis,baseShade);column->shade=baseShade;column->visibility=vis;column->shift=globalshiftval;
        column->stride=ylookup[1];column->texture=(unsigned char *)buf;column->destination=(unsigned char *)(x+frameoffset+ylookup[y1]);
        column->filtered=0;column->texture_height=hdh;column->tile=globalpicnum;
        if(filtered&&lwal==lwall){
            hdx=((lwal[x]<<2)+(td_lwall4[x]&3)+globalxpanning*4)%hdw;if(hdx<0)hdx+=hdw;
            column->texture=filtered+hdx*hdh;column->shift=globalshiftval-2;column->filtered=1;
        }
        column->texture_base=column->filtered?filtered:(unsigned char *)waloff[globalpicnum];
        /* Mode zero keeps the original per-column module entry for timing. */
        if(batch_size==1){
            if(!td_draw_wall_column(column)){rawbuf[0]=buf;td_flush_wall_columns(columns,rawbuf,1);}
            continue;
        }
        rawbuf[count]=buf;
        if(++count==batch_size){td_flush_wall_columns(columns,rawbuf,count);count=0;}
    }
    if(count)td_flush_wall_columns(columns,rawbuf,count);
    faketimerhandler();
}
wallscan(long x1,long x2,short *uwal,short *dwal,long *swal,long *lwal)
{
    long saved=globalshade;
    if(td_render_wall<0||td_wall_lights(td_render_wall,td_render_sector)||td_texture_active()||td_light_deferred()||td_world_active()||(td_verifying&&getenv("TUINDUKE_TEST_CPU_OPAQUE_REFERENCE")))td_lit_wallscan(x1,x2,uwal,dwal,swal,lwal);
    else {
        long x,top,bottom;globalshade=td_render_wall<0?saved:td_ambient_shade(saved,globalpicnum,td_render_sector);td_classic_wallscan(x1,x2,uwal,dwal,swal,lwal);
        if(td_world_active())for(x=x1;x<=x2;x++){
            top=max(uwal[x],umost[x]);bottom=min(dwal[x],dmost[x]);
            if(bottom>top)td_world_capture(x+frameoffset+ylookup[top],ylookup[1],bottom-top,0);
        }
    }
    globalshade=saved;
}
'@
$wallPosition = $engine.IndexOf('wallscan(long x1, long x2, short *uwal, short *dwal, long *swal, long *lwal)')
if ($wallPosition -lt 0) { throw 'Original wallscan not found.' }
$engine = $engine.Remove($wallPosition,8).Insert($wallPosition,'td_classic_wallscan')
$engine = $engine.Insert($wallPosition,$litWall)
$engine = Replace-Function $engine 'nextpage' @'
nextpage()
{
    td_profile_scope(9,1);td_overlay();td_profile_scope(9,0); td_present(); td_pump();
    beforedrawrooms = 1; numframes++;
    if (totalclock >= lastageclock+8 || totalclock < lastageclock)
        { lastageclock=totalclock; agecache(); }
}
'@
# Stereo VGA interrupt handlers are DOS hardware paths, unused in the native build.
$start = $engine.IndexOf('stereohandler1()')
$end = $engine.IndexOf('loopnumofsector(', $start)
if ($start -lt 0 -or $end -lt 0) { throw 'Could not isolate DOS stereo handlers.' }
# Keep the opening return-type prefix out as well.
$start = $engine.LastIndexOf("`n",$start) + 1
$engine = $engine.Substring(0,$start) + "setstereo(long mode) { stereomode=0; return 0; }`r`n" + $engine.Substring($end)
$engine += @'

long td_engine_slope_denominator(short sect)
{
    walltype *a=&wall[sector[sect].wallptr],*b=&wall[a->point2];long dx=b->x-a->x,dy=b->y-a->y;
    return nsqrtasm(dx*dx+dy*dy)<<5;
}
'@
$screenSpriteStart=$engine.IndexOf('drawsprite (long snum)')
if($screenSpriteStart -lt 0){throw 'Security sprite wrapper hook missing'}
$engine=$engine.Remove($screenSpriteStart,10).Insert($screenSpriteStart,'td_classic_drawsprite')
$screenSpriteWrapper=@'
int td_classic_drawsprite(long);
drawsprite(long snum)
{
    long i; spritetype *s=tspriteptr[snum],*b;
    if(!s->xrepeat||!s->yrepeat)return;
    /* Conversion to a volume must retain the authored plane visibility. */
    if(s->cstat&32768)return;
    if((s->cstat&64)&&((s->cstat&48)==16)&&dmulscale6(globalposx-s->x,sintable[(s->ang+512)&2047],globalposy-s->y,sintable[s->ang&2047])<=0)return;
    if((s->cstat&64)&&((s->cstat&48)==32)&&((globalposz>s->z)==((s->cstat&8)==0)))return;
    if(!td_control_visible(s))return;
    /* A floor decal's centre may sort closer than a body resting on it.
       Pull remaining same-sector decals beneath that object, once only. */
    if(!td_floor_blood(s)&&(s->cstat&48)!=32){
        for(i=spritesortcnt-1;i>=0;i--){
            b=tspriteptr[i];
            if(b!=s&&b->owner>=0&&b->xrepeat&&b->sectnum==s->sectnum&&td_floor_blood(b)){
                drawsprite(i);b->xrepeat=b->yrepeat=0;
            }
        }
    }
    td_blood_plane_z=s->z;
    td_security_sprite_begin(tspriteptr[snum]);
    td_blood_sprite_begin(tspriteptr[snum]);
    td_profile_scope(2,1);td_classic_drawsprite(snum);td_profile_scope(2,0);
    td_blood_sprite_end();
    td_security_sprite_end();
}
'@
$engine=$engine.Insert($screenSpriteStart,$screenSpriteWrapper+"`r`n")
$occlusionCode=Get-Content (Join-Path $taskRoot 'win32/geometry-occlusion.inc') -Raw
$maskStart=$engine.IndexOf('drawmasks()')
if($maskStart -lt 0){throw 'Geometry clipping cache insertion hook missing'}
$engine=$engine.Insert($maskStart,$occlusionCode+"`r`n")
$engine=$engine.Replace('for(i=spritesortcnt-1;i>=0;i--) tspriteptr[i] = &tsprite[i];',"td_occlusion_begin();`r`n    for(i=spritesortcnt-1;i>=0;i--) tspriteptr[i] = &tsprite[i];")
$engine=[regex]::Replace($engine,'(?m)^(\s*)(drawvox\(tspr->[^\r\n]+;)', '$1td_voxel_source_sector=tspr->sectnum;td_profile_scope(3,1);$2td_profile_scope(3,0);')
$bloodSpanHook=@'
    if(globalpicnum>=6040&&globalpicnum<=6102){
        td_blood_geometry_hline(x1,x2,y,(unsigned long)bx,(unsigned long)by,(unsigned long)asm1,(unsigned long)asm2);
        if(globalorientation&2)transarea+=x2-x1;
        return;
    }
'@
$spriteHlineStart=$engine.IndexOf('ceilspritehline (long x2, long y)')
$spriteHlineEnd=$engine.IndexOf('setsprite(short spritenum,',$spriteHlineStart)
if($spriteHlineStart -lt 0 -or $spriteHlineEnd -lt 0){throw 'Blood floor span hook missing'}
$spriteHline=$engine.Substring($spriteHlineStart,$spriteHlineEnd-$spriteHlineStart)
$spriteHline=$spriteHline.Replace('if ((globalorientation&2) == 0)',$bloodSpanHook+"`r`n"+'if ((globalorientation&2) == 0)')
$engine=$engine.Remove($spriteHlineStart,$spriteHlineEnd-$spriteHlineStart).Insert($spriteHlineStart,$spriteHline)
Set-Content -LiteralPath (Join-Path $generated 'ENGINE.C') -Value $engine -Encoding Ascii

$game = Get-Content -LiteralPath (Join-Path $generated 'GAME.C') -Raw
$spawnStart = $game.IndexOf('short spawn( short j, short pn )')
$spawnEnd = $game.IndexOf('void animatesprites(', $spawnStart)
if($spawnStart -lt 0 -or $spawnEnd -lt 0){throw 'Original spawn function not found.'}
$spawnCode = $game.Substring($spawnStart,$spawnEnd-$spawnStart)
$spawnReturn = $spawnCode.LastIndexOf('    return i;')
if($spawnReturn -lt 0){throw 'Original spawn return not found.'}
$spawnCode = $spawnCode.Insert($spawnReturn,"    if(j>=0){td_explosion_spawn(i);td_blood_explosion(i,j);}`r`n")
$game = $game.Substring(0,$spawnStart)+$spawnCode+$game.Substring($spawnEnd)
$game=$game.Replace('drawmasks();','td_blood_render(); td_impact_render(); td_wind_render(); td_profile_scope(5,1);drawmasks();td_profile_scope(5,0);')
$game=$game.Replace('    updateinterpolations();', '    updateinterpolations(); td_monster_motion_tick();')
$motionHook="        sect = s->sectnum;`r`n        t1 = T2;t3 = T4;t4 = T5;"
if(-not $game.Contains($motionHook)){throw 'Monster presentation interpolation hook missing'}
$game=$game.Replace($motionHook,"        td_monster_motion_render(t,smoothratio);`r`n"+$motionHook)
$game=$game.Replace('displayweapon(screenpeek);','td_profile_scope(7,1);if(td_verifying)td_verify_weapon_pose(screenpeek);displayweapon(screenpeek);td_profile_scope(7,0);')
$game=$game.Replace('coolgaugetext(screenpeek);','td_profile_scope(8,1);coolgaugetext(screenpeek);td_profile_scope(8,0);')
$game=$game.Replace('void displayrest(long smoothratio)','void td_classic_displayrest(long smoothratio)')
$game="void td_classic_displayrest(long);void displayrest(long ratio){td_profile_scope(6,1);td_classic_displayrest(ratio);td_profile_scope(6,0);}`r`n"+$game
$game = $game.Replace('setaspect(oyrepeat,yxaspect);','setaspect(mulscale16(oyrepeat,td_view_range()),yxaspect);').Replace('setaspect(i>>1,yxaspect);','setaspect(mulscale16(i>>1,td_view_range()),yxaspect);')
$game = Replace-Function $game 'printstr' 'void printstr(short x, short y, char string[81], char attribute) { printf("%s\n",string); }'
$game = Replace-Function $game 'binscreen' 'void binscreen(void) { }'
$game = Replace-Function $game 'copyprotect' 'void copyprotect(void) { td_boot(); }'
$game = $game.Replace('initgroupfile("duke3d.grp");','if(initgroupfile(getenv("TUINDUKE_GRP"))<0) { fprintf(stderr,"Cannot open Duke GRP archive.\n"); exit(1); }')
$game = $game.Replace('loadpics("tiles000.art");','loadpics("tiles000.art"); td_assets_load();')
$game = $game.Replace('    ss = ud.screen_size; if (ss < 4) return;', '    if(td_draw_compact_hud(snum))return; ss = ud.screen_size; if (ss < 4) return;')
$game = $game.Replace('void main(int argc,char **argv)','void td_game_main(int argc,char **argv)')
$game = $game.Replace('   CONFIG_ReadSetup();',"   CONFIG_ReadSetup();`r`n   td_configure();")
# Native startup skips the DOS/CD logo sequence; the original menu and game follow.
$game = $game.Replace('        showtwoscreens();','        ;')
$game = $game.Replace('    smoothratio = min(max(smoothratio,0),65536);',"    smoothratio = min(max(smoothratio,0),65536);`r`n    td_frame_begin();")
$game = $game.Replace('dointerpolations(smoothratio);','dointerpolations(smoothratio); td_profile_scope(4,1);td_frame_lights();td_profile_scope(4,0);')
$game = $game.Replace('i = min(max((totalclock-ototalclock)*(65536L/TICSPERFRAME),0),65536);','i = td_smooth_ratio(min(max((totalclock-ototalclock)*(65536L/TICSPERFRAME),0),65536));')
$game = $game.Replace('        enterlevel(MODE_GAME);',"        enterlevel(MODE_GAME);`r`n        td_test_light_view();")
$game = $game.Replace('    genspriteremaps();',"    puts(`"Building palette remaps`");`r`n    genspriteremaps();`r`n    puts(`"Palette remaps ready`");")
# Keep CON animation frames, while a voxel supplies the viewing angle itself.
$game=$game.Replace('t->picnum += k + ( *(long *)t4 ) + l * t3;','t->picnum += td_voxel_angle_frame(t,t->picnum+( *(long *)t4 )+l*t3,k) + ( *(long *)t4 ) + l * t3;')
$game=$game.Replace('t->picnum = s->picnum+k;','t->picnum = s->picnum+td_voxel_angle_frame(t,s->picnum,k);')
$game=$game.Replace('t->picnum = RPG+k;','t->picnum = RPG+td_voxel_angle_frame(t,RPG,k);')
$game=$game.Replace('t->picnum = RECON+k;','t->picnum = RECON+(k>=7?7:0)+td_voxel_angle_frame(t,RECON+(k>=7?7:0),k%7);')
$game=$game.Replace('if(camsprite >= 0 && hittype[OW].temp_data[0] == 1)','if(!td_security_has_frame(i) && camsprite >= 0 && hittype[OW].temp_data[0] == 1)')
$game = $game.Replace('        newgame(ud.m_volume_number,ud.m_level_number,ud.m_player_skill);',"        puts(`"Starting original newgame`");`r`n        newgame(ud.m_volume_number,ud.m_level_number,ud.m_player_skill);")
$game = $game.Replace('        puts("Starting original newgame");', '        if(td_verifying&&getenv("TUINDUKE_TEST_MENU_VOICE")){globalskillsound=DUKE_GETWEAPON2;sound(globalskillsound);printf("Menu skill voice started: sound=%d lock=%d\n",globalskillsound,Sound[globalskillsound].lock);} puts("Starting original newgame");')
$game = [regex]::Replace($game,'void gameexit\(char \*t\)\s*\{\s*short i;',"void gameexit(char *t)`r`n{`r`n    short i;`r`n    td_record_exit(t);")
$game = $game.Replace('    if(qe == 0 && KB_KeyPressed',"    td_pump();`r`n    if(qe == 0 && KB_KeyPressed")
$game = $game.Replace('    while((packbufleng = getpacket',"    td_pump();`r`n    while((packbufleng = getpacket")
$game = $game.Replace('    pp = &ps[screenpeek];',"    td_hud_gutters();`r`n    pp = &ps[screenpeek];")
Set-Content -LiteralPath (Join-Path $generated 'GAME.C') -Value $game -Encoding Ascii
$menus = Get-Content -LiteralPath (Join-Path $generated 'MENUES.C') -Raw
$menus = $menus.Replace('saveplayer(signed char spot)','td_original_saveplayer(signed char spot)').Replace('loadplayer(signed char spot)','td_original_loadplayer(signed char spot)')
$menus = $menus.Replace('        case 200:',"        case 20201: td_mouse_options_draw(); break;`r`n        case 200: td_options_draw(); break;`r`n        case 20200:")
$menus = $menus.Replace('        case 20201:', '        case 20202: td_video_options_draw(); break; case 20201:')
$menus = $menus.Replace('        case 20202:', '        case 20300: break; case 20202:')
Set-Content -LiteralPath (Join-Path $generated 'MENUES.C') -Value $menus -Encoding Ascii
$premap = Get-Content -LiteralPath (Join-Path $generated 'PREMAP.C') -Raw
$premap = $premap.Replace('while(Sound[globalskillsound].lock>=200);','while(Sound[globalskillsound].lock>=200)td_wait_tick();')
$premap = $premap.Replace('squarerotatetile(wn);','squarerotatetile(wn); td_texture_invalidate(wn); td_refresh_screen(wn);')
$premap = $premap.Replace('resettimevars();  // Here we go','resettimevars(); td_level_ready(); printf("Level ready: episode=%d level=%d\n",ud.volume_number+1,ud.level_number+1); // Here we go')
Set-Content -LiteralPath (Join-Path $generated 'PREMAP.C') -Value $premap -Encoding Ascii
$actors = Get-Content -LiteralPath (Join-Path $generated 'ACTORS.C') -Raw
foreach($name in 'guts','gutsdir'){
 $signature="void $name"+'(spritetype *s,short gtype, short n, short p)'
 $renamed="void td_classic_$name"+'(spritetype *s,short gtype, short n, short p)'
 $wrapper="void td_classic_$name"+'(spritetype *,short,short,short);'+"`r`n"+$signature+"{td_blood_gib(s);td_classic_$name"+'(s,gtype,n,p);}'+"`r`n"
 if(!$actors.Contains($signature)){throw 'Blood gib hook not found'}
 $actors=$actors.Replace($signature,$wrapper+$renamed)
}
$actors = $actors.Replace('    i = headspritestat[2];',"    td_monsters_tick();`r`n    i = headspritestat[2];").Replace('    i = headspritestat[1];',"    td_monsters_tick();`r`n    i = headspritestat[1];")
Set-Content -LiteralPath (Join-Path $generated 'ACTORS.C') -Value $actors -Encoding Ascii
$sector=Get-Content -LiteralPath (Join-Path $generated 'SECTOR.C') -Raw
$hitWrapper=@'
void td_classic_checkhitsprite(short,short);
void checkhitsprite(short i,short sn){td_blood_hit(i,sn);td_classic_checkhitsprite(i,sn);}
void td_classic_checkhitsprite(short i,short sn)
'@
$sector=$sector.Replace('void checkhitsprite(short i,short sn)',$hitWrapper)
$wallHit='void checkhitwall(short spr,short dawallnum,long x,long y,long z,short atwith)'
if(-not $sector.Contains($wallHit)){throw 'Wall impact hook missing'}
$sector=$sector.Replace($wallHit,"void td_classic_checkhitwall(short,short,long,long,long,short);`r`n"+$wallHit+"{td_impact_wall(spr,dawallnum,x,y,z,atwith);td_classic_checkhitwall(spr,dawallnum,x,y,z,atwith);}`r`nvoid td_classic_checkhitwall(short spr,short dawallnum,long x,long y,long z,short atwith)")
$sector=$sector.Replace('short findplayer(spritetype *s,long *d)','short td_original_findplayer(spritetype *s,long *d)')
$sector=$sector.Replace('xyzmirror(OW,PN);','td_security_refresh(i,OW,PN);')
Set-Content -LiteralPath (Join-Path $generated 'SECTOR.C') -Value $sector -Encoding Ascii
$player=Get-Content -LiteralPath (Join-Path $generated 'PLAYER.C') -Raw
$player=$player.Replace('void shoot(short i,short atwith)','void td_original_shoot(short i,short atwith)')
Set-Content -LiteralPath (Join-Path $generated 'PLAYER.C') -Value $player -Encoding Ascii
$gamedef=Get-Content -LiteralPath (Join-Path $generated 'GAMEDEF.C') -Raw
$moveStart=$gamedef.IndexOf('void move(void)')
if($moveStart -lt 0){$moveStart=$gamedef.IndexOf('void move()')}
if($moveStart -lt 0){throw 'Original CON movement function missing'}
$moveEnd=$gamedef.IndexOf('char parse(void);',$moveStart)
$moveCode=$gamedef.Substring($moveStart,$moveEnd-$moveStart)
$moveCode=$moveCode.Replace('long daxvel;','long daxvel; int td_walk_divisor=1;')
foreach($mask in 1,3){
    $gate="if( (g_t[0]&$mask) || ps[g_p].actorsqu == g_i ) return;"
    if(-not $moveCode.Contains($gate)){throw "Original walking cadence gate $mask missing"}
    $cadence=$mask+1
    $moveCode=$moveCode.Replace($gate,"if(ps[g_p].actorsqu == g_i)return; td_walk_divisor=td_monster_walk_divisor(g_i,$cadence); if(td_walk_divisor==1&&(g_t[0]&$mask))return;")
}
$moveCode=$moveCode.Replace('hittype[g_i].movflag = movesprite(g_i,','hittype[g_i].movflag = td_monster_walk_move(g_i,').Replace('g_sp->zvel,CLIPMASK0);','g_sp->zvel,CLIPMASK0,td_walk_divisor);')
$gamedef=$gamedef.Remove($moveStart,$moveEnd-$moveStart).Insert($moveStart,$moveCode)
$gamedef=$gamedef.Replace('char parse(void);',(Get-Content (Join-Path $taskRoot 'win32/monster-walk-verify.inc') -Raw)+"`r`nchar parse(void);")
$gamedef=$gamedef.Replace("        case 91:`r`n            j = cansee", "        case 91: if(td_notarget&&ud.multimode<2&&badguy(g_sp)){parseifelse(0);break;}`r`n            j = cansee")
$visionHook="        case 5:`r`n        {`r`n            spritetype *s;`r`n            short sect;"
if(-not $gamedef.Contains($visionHook)){throw 'CON target visibility hook not found'}
$gamedef=$gamedef.Replace($visionHook,$visionHook+"`r`n            if(td_notarget&&ud.multimode<2&&badguy(g_sp)){parseifelse(0);break;}")
$gamedef=$gamedef.Replace('    if(a == -1) a = 0;',"    if(a == -1) a = 0;`r`n    if(td_notarget&&ud.multimode<2&&badguy(g_sp))a&=~(face_player|face_player_slow|face_player_smart|seekplayer|fleeenemy);")
$gamedef=$gamedef.Replace("        case 25:`r`n            insptr++;", "        case 25:`r`n            insptr++;`r`n            if(td_notarget&&ud.multimode<2&&badguy(g_sp)&&*insptr<0){insptr++;break;}")
Set-Content -LiteralPath (Join-Path $generated 'GAMEDEF.C') -Value $gamedef -Encoding Ascii
Get-ChildItem -LiteralPath $generated -Filter '*.C' | ForEach-Object {
    $code = Get-Content -LiteralPath $_.FullName -Raw
    foreach ($pair in @(@('KB_GetCh','KB_Getch'),@('KB_FlushKeyBoardQueue','KB_FlushKeyboardQueue'),@('testcallback','TestCallBack'),@('Music_SetVolume','MUSIC_SetVolume'),@('PlayMusic','playmusic'),@('Shutdown','ShutDown'))) {
        $code = [regex]::Replace($code,'\b'+$pair[0]+'\b',$pair[1])
    }
    # Native FX_StopSound delivers exactly one completion callback itself.
    $code = [regex]::Replace($code,'(?m)^\s*TestCallBack\((?:num|DUKE_SCREAM)\);\s*$','')
    Set-Content -LiteralPath $_.FullName -Value $code -Encoding Ascii
}
Write-Output $generated
