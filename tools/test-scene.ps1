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
$batch = Join-Path $output 'scene-tests.cmd'
@"
@echo off
call "$devcmd" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cd /d "$output"
cl /nologo /std:c++17 /EHsc /permissive- /W4 /WX /Od /Zi /RTC1 /I"$taskRoot\native" "$taskRoot\native\td_scene.cpp" "$taskRoot\tests\test_scene.cpp" /Fe:test_scene.exe
if errorlevel 1 exit /b 1
test_scene.exe "$grp" "$taskRoot\config\texture-lights.csv"
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $batch -Encoding Ascii
& $env:ComSpec /d /c $batch
if ($LASTEXITCODE -ne 0) { throw "Scene verification failed ($LASTEXITCODE)." }
