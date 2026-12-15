param([switch]$Link,[switch]$LegacyLighting)
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
& (Join-Path $PSScriptRoot 'prepare-original.ps1') | Out-Null
& python (Join-Path $PSScriptRoot 'prepare-texture-renderer.py')
if($LASTEXITCODE -ne 0){throw 'Source texture renderer hooks failed.'}
& python (Join-Path $PSScriptRoot 'generate-lighting-shader.py')
if($LASTEXITCODE -ne 0){throw 'Lighting compute shader generation failed.'}
& python (Join-Path $PSScriptRoot 'generate-xbrz.py')
if($LASTEXITCODE -ne 0){throw 'xBRZ shader generation failed.'}
& python (Join-Path $PSScriptRoot 'generate-retro-blood.py')
if($LASTEXITCODE -ne 0){throw 'Retro blood artwork generation failed.'}
$shaderNotices=Join-Path $taskRoot 'build/playable/licenses/xbrz'
New-Item -ItemType Directory -Force $shaderNotices | Out-Null
foreach($notice in 'README.md','COPYING.GPL-3.0.txt','xbrz-freescale.glsl'){
 Copy-Item (Join-Path $taskRoot "win32/shaders/$notice") $shaderNotices -Force
}
$hqNotices=Join-Path $taskRoot 'build/playable/licenses/hq4x'
$bloodNotices=Join-Path $taskRoot 'build/playable/licenses/doomretro-blood'
New-Item -ItemType Directory -Force $bloodNotices | Out-Null
Copy-Item (Join-Path $taskRoot 'win32/licenses/DOOM-RETRO-GPL-3.0.md') $bloodNotices -Force
New-Item -ItemType Directory -Force $hqNotices | Out-Null
foreach($notice in 'README.md','COPYING.LGPL-2.1.txt','hq4x.glsl','hq4x-original.cg','hqx-original.inc','hq4x.png'){
 Copy-Item (Join-Path $taskRoot "win32/shaders/$notice") $hqNotices -Force
}
Copy-Item (Join-Path $taskRoot 'win32/shaders/hq4x-lut.rgba') (Join-Path $taskRoot 'build/playable/hq4x-lut.rgba') -Force
$watcom = Join-Path $taskRoot 'toolchains\watcom'
$output = Join-Path $taskRoot 'build\playable'
& (Join-Path $PSScriptRoot 'build-voxel-autoload.ps1')
$source = Join-Path $output 'src'
$modernLighting=$Link -and !$LegacyLighting
if($modernLighting){& (Join-Path $PSScriptRoot 'build-modern-lighting.ps1')}
$sources = @('game','actors','gamedef','global','menues','player','premap','sector','sounds','rts','config','animlib','engine','cache1d','mmulti')
$batch = @(
 '@echo off',
 "set WATCOM=$watcom",
 "set PATH=$watcom\binnt64;$watcom\binnt;%PATH%",
 "set INCLUDE=$watcom\h;$watcom\h\nt",
 "cd /d `"$output`""
)
foreach ($name in $sources) {
 $optimization=if($name -eq 'engine'){'-otex -fpi87 -fp5'}else{'-orb'}
 $batch += "wcc386 -zq -bt=nt -bm -mf -5r $optimization -s -w0 -dTD_WINDOWS -i=`"$source`" -i=`"$taskRoot\win32`" -fo=$name.obj `"$source\$name.c`""
 $batch += 'if errorlevel 1 exit /b 1'
}
$batch += "wasm -zq -fo=a.obj `"$source\a.asm`""
$batch += 'if errorlevel 1 exit /b 1'
if ($Link) {
 Copy-Item -LiteralPath (Join-Path $taskRoot 'win32/afterburn.ico') -Destination $output -Force
 $batch += "wrc -q -r -bt=nt -fo=afterburn.res `"$taskRoot\win32\afterburn.rc`""
 $batch += 'if errorlevel 1 exit /b 1'
 Copy-Item -LiteralPath (Join-Path $taskRoot 'upstream-original\source\mact\MACT386.LIB') -Destination (Join-Path $output 'mact.lib') -Force
 Copy-Item -LiteralPath (Join-Path $taskRoot 'upstream-original\source\BUTWCD4.LIB') -Destination (Join-Path $output 'butw.lib') -Force
 $batch += "wcc386 -zq -bt=nt -bm -mf -5r -s -w0 -i=`"$source`" -i=`"$taskRoot\win32`" -fo=platform.obj `"$taskRoot\win32\platform.c`""
 $batch += 'if errorlevel 1 exit /b 1'
 foreach ($nativeName in 'audio','lighting','settings','presentation','gpu','assets','texture_filter','voxels','console','security','blood') {
  $nativeSource=if($nativeName -eq 'lighting' -and $modernLighting){Join-Path $taskRoot 'build/modern-lighting/lighting_bridge.c'}else{Join-Path $taskRoot "win32/$nativeName.c"}
  $warnings=if($nativeName -eq 'blood'){'-w4 -we'}else{'-w0'}
  $batch += "wcc386 -zq -bt=nt -bm -mf -5r -fpi87 -fp5 -otexan -s $warnings -i=`"$source`" -i=`"$taskRoot\win32`" -i=`"$taskRoot\enhancements`" -fo=$nativeName.obj `"$nativeSource`""
  $batch += 'if errorlevel 1 exit /b 1'
 }
 $batch += "wcc386 -zq -bt=nt -bm -mf -5r -s -w0 -i=`"$taskRoot\enhancements`" -fo=td_pcm.obj `"$taskRoot\enhancements\td_pcm.c`""
 $batch += 'if errorlevel 1 exit /b 1'
 $linkText = @(
  'system nt_win', 'option map', 'option stack=2048k', 'option resource=afterburn.res', 'name TuinDukeEnhanced.exe',
  ('file '+(($sources + @('a','platform','audio','lighting','settings','presentation','gpu','assets','texture_filter','voxels','console','security','blood','td_pcm') | ForEach-Object { "$_` .obj".Replace(' ','') }) -join ',')),
  'library mact,butw',
  'library user32,gdi32,kernel32,winmm,opengl32'
 )
 $linkText -join "`r`n" | Set-Content -LiteralPath (Join-Path $output 'playable.lnk') -Encoding Ascii
 $batch += 'wlink @playable.lnk'
}
$batch += 'exit /b %errorlevel%'
$batchPath = Join-Path $output 'build.cmd'
$batch -join "`r`n" | Set-Content -LiteralPath $batchPath -Encoding Ascii
& $env:ComSpec /d /c $batchPath
if ($LASTEXITCODE -ne 0) { throw "Original-engine Windows build failed ($LASTEXITCODE)." }
Copy-Item -LiteralPath (Join-Path $taskRoot 'config\texture-lights.csv') -Destination $output -Force
Copy-Item -LiteralPath (Join-Path $taskRoot 'engine/BUILDLIC.TXT') -Destination $output -Force
if(!(Test-Path -LiteralPath (Join-Path $output 'steam-art.bin'))){
 & python (Join-Path $PSScriptRoot 'import-steam-art.py')
 if($LASTEXITCODE -ne 0){throw 'Local Steam artwork import failed.'}
}
& (Join-Path $PSScriptRoot 'build-texture-filter.ps1')
$settingsPath = Join-Path $taskRoot 'local.settings.json'
$iniPath = Join-Path $output 'TuinDukeEnhanced.ini'
if ((Test-Path -LiteralPath $settingsPath) -and !(Test-Path -LiteralPath $iniPath)) {
 $settings = Get-Content -LiteralPath $settingsPath -Raw | ConvertFrom-Json
 "[Data]`r`nGRP=$($settings.gameData.grpPath)" | Set-Content -LiteralPath $iniPath -Encoding Ascii
}

