param([switch]$Smoke)
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
$vswhere = Join-Path ${env:ProgramFiles(x86)} 'Microsoft Visual Studio\Installer\vswhere.exe'
$installation = & $vswhere -latest -products '*' -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
if (!$installation) { throw 'Visual Studio C++ Build Tools were not found.' }
$devcmd = Join-Path $installation 'Common7\Tools\VsDevCmd.bat'
$output = Join-Path $taskRoot 'build\windows'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$batch = Join-Path $output 'build.cmd'
@"
@echo off
call "$devcmd" -no_logo -arch=x64 -host_arch=x64
if errorlevel 1 exit /b 1
cd /d "$output"
cl /nologo /std:c++17 /EHsc /permissive- /W4 /WX /O2 /MT /DUNICODE /D_UNICODE "$taskRoot\native\windows_main.cpp" "$taskRoot\native\td_scene.cpp" /Fe:TuinDukeEnhanced-Lighting.exe /link /SUBSYSTEM:WINDOWS user32.lib gdi32.lib comctl32.lib comdlg32.lib shell32.lib uxtheme.lib /MANIFEST:EMBED /MANIFESTINPUT:"$taskRoot\native\app.manifest"
exit /b %errorlevel%
"@ | Set-Content -LiteralPath $batch -Encoding Ascii
& $env:ComSpec /d /c $batch
if ($LASTEXITCODE -ne 0) { throw "Windows build failed ($LASTEXITCODE)." }
Copy-Item -LiteralPath (Join-Path $taskRoot 'config\texture-lights.csv') -Destination $output -Force
$settingsPath = Join-Path $taskRoot 'local.settings.json'
$iniPath = Join-Path $output 'TuinDukeEnhanced.ini'
if ((Test-Path -LiteralPath $settingsPath) -and !(Test-Path -LiteralPath $iniPath)) {
    $settings = Get-Content -LiteralPath $settingsPath -Raw | ConvertFrom-Json
    "[Data]`r`nGRP=$($settings.gameData.grpPath)" | Set-Content -LiteralPath $iniPath -Encoding Unicode
}
if ($Smoke) {
    $settings = Get-Content -LiteralPath (Join-Path $taskRoot 'local.settings.json') -Raw | ConvertFrom-Json
    $grp = $settings.gameData.grpPath
    # Headless validation: this mode opens no window and exits after exporting.
    & (Join-Path $output 'TuinDukeEnhanced-Lighting.exe') --grp $grp --smoke | Out-Null
    if ($LASTEXITCODE -ne 0) { throw "Windows smoke check failed ($LASTEXITCODE)." }
    Get-Content -LiteralPath (Join-Path $output 'smoke-result.txt')
}
Write-Output (Join-Path $output 'TuinDukeEnhanced-Lighting.exe')
