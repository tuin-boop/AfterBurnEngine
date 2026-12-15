$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$installation) { throw 'Visual Studio C++ Build Tools were not found.' }
$devcmd = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$output = Join-Path $taskRoot 'build\tests'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$settings = Get-Content -LiteralPath (Join-Path $taskRoot 'local.settings.json') -Raw | ConvertFrom-Json
$grp = $settings.gameData.grpPath
$batch = Join-Path $output 'audio-tests.cmd'
@"
@echo off
call "$devcmd" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cd /d "$output"
cl /nologo /TC /W4 /WX /D_CRT_SECURE_NO_WARNINGS /Od /Zi /RTC1 /I"$taskRoot\enhancements" "$taskRoot\enhancements\td_pcm.c" "$taskRoot\tests\test_pcm.c" /Fe:test_pcm.exe
if errorlevel 1 exit /b 1
test_pcm.exe "$grp"
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $batch -Encoding Ascii
& $env:ComSpec /d /c $batch
if ($LASTEXITCODE -ne 0) { throw "Audio verification failed ($LASTEXITCODE)." }
