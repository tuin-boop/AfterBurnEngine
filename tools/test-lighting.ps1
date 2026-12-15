$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$installation) { throw 'Visual Studio C++ Build Tools were not found.' }
$devcmd = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$output = Join-Path $taskRoot 'build\tests'
New-Item -ItemType Directory -Force -Path $output | Out-Null
# Keep all generated compiler output inside this workspace.
$batch = Join-Path $output 'run.cmd'
@"
@echo off
call "$devcmd" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cd /d "$output"
cl /nologo /TC /W4 /WX /Od /Zi /RTC1 /I"$taskRoot\enhancements" "$taskRoot\enhancements\td_light.c" "$taskRoot\tests\test_light.c" /Fe:test_light.exe
if errorlevel 1 exit /b 1
test_light.exe
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $batch -Encoding Ascii
& $env:ComSpec /d /c $batch
if ($LASTEXITCODE -ne 0) { throw "Lighting verification failed ($LASTEXITCODE)." }
