$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
& python (Join-Path $PSScriptRoot 'prepare-texture-filter.py')
if($LASTEXITCODE -ne 0){throw 'HQ4x source preparation failed'}
$filterWork=Join-Path $taskRoot 'build/texture-filter'
if(!(Test-Path (Join-Path $filterWork 'pending-stamp.txt'))){return}
$vswhere=Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio/Installer/vswhere.exe'
$vs=& $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if(!$vs){throw 'Visual Studio C++ Build Tools are required for artwork filtering'}
$dev=Join-Path $vs 'Common7/Tools/VsDevCmd.bat'
$batch=@('@echo off',('call "'+$dev+'" -no_logo -arch=x64 -host_arch=x64'),('cd /d "'+$filterWork+'"'),
 ('cl /nologo /O2 /MT /EHsc "'+$PSScriptRoot+'\hq4x-art.cpp" /Fe:hq4x-art.exe'),'exit /b %errorlevel%')
$batch|Set-Content (Join-Path $filterWork 'compile.cmd') -Encoding Ascii
& $env:ComSpec /d /c (Join-Path $filterWork 'compile.cmd')
if($LASTEXITCODE -ne 0){throw 'Artwork filter compilation failed'}
$pendingCache=Join-Path $filterWork 'hq4x-art.pending.bin'
& (Join-Path $filterWork 'hq4x-art.exe') (Join-Path $filterWork 'input.bin') (Join-Path $taskRoot 'win32/shaders/hq4x-lut.rgba') $pendingCache
if($LASTEXITCODE -ne 0){throw 'HQ4x source artwork reconstruction failed'}
Move-Item -LiteralPath $pendingCache -Destination (Join-Path $taskRoot 'build/playable/hq4x-art.bin') -Force
Move-Item (Join-Path $filterWork 'pending-stamp.txt') (Join-Path $filterWork 'stamp.txt') -Force
