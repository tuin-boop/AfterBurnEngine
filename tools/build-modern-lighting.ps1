param([string]$OutputDirectory='')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
if($OutputDirectory){$output=(Resolve-Path -LiteralPath $OutputDirectory).Path}
$generated=Join-Path $taskRoot 'build/modern-lighting'
$headers=Join-Path $generated 'src'
New-Item -ItemType Directory -Force $headers|Out-Null
Copy-Item (Join-Path $output 'src/*.H') $headers -Force
Set-Content (Join-Path $headers 'bios.h') ''
$music=Join-Path $headers 'music.h'
(Get-Content $music -Raw).Replace('int cdecl ( *function )','int ( __cdecl *function )')|Set-Content $music
& python (Join-Path $PSScriptRoot 'generate-modern-lighting.py')
if($LASTEXITCODE -ne 0){throw 'Lighting ABI generation failed.'}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Visual Studio C++ Build Tools are required for modern lighting.'}
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$batch=@('@echo off',('call "'+$dev+'" -no_logo -arch=x86 -host_arch=x64'),'if errorlevel 1 exit /b 1',
 ('cl /nologo /LD /MT /O2 /Ob3 /Oi /arch:SSE2 /fp:precise /GS- /W0 /Dcdecl=__cdecl /I"'+$headers+'" /I"'+$taskRoot+'\win32" /Fo"'+$output+'\lighting_dll.obj" "'+$generated+'\lighting.cpp" /link /MAP:"'+$output+'\lighting-modern.map" /OUT:"'+$output+'\lighting-modern.dll" /IMPLIB:"'+$generated+'\lighting-modern.lib"'),'exit /b %errorlevel%')
$path=Join-Path $generated 'compile.cmd';$batch|Set-Content $path -Encoding Ascii
& $env:ComSpec /d /c $path
if($LASTEXITCODE -ne 0){throw 'Modern lighting compilation failed.'}
