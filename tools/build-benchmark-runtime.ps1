param([string]$RuntimeDirectory='build/benchmark-runtime')
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$live=Join-Path $taskRoot 'build/playable'
$stage=(Resolve-Path -LiteralPath $RuntimeDirectory).Path
if($stage -eq $live){throw 'Use a separate benchmark runtime.'}
& (Join-Path $PSScriptRoot 'prepare-original.ps1')
foreach($generator in 'prepare-texture-renderer.py','generate-lighting-shader.py'){
 & python (Join-Path $PSScriptRoot $generator)
 if($LASTEXITCODE -ne 0){throw "Source generation failed: $generator"}
}
Copy-Item -LiteralPath (Join-Path $live 'src') -Destination $stage -Recurse -Force
& (Join-Path $PSScriptRoot 'build-modern-lighting.ps1') -OutputDirectory $stage
$batch=(Get-Content (Join-Path $live 'build.cmd') -Raw).Replace($live,$stage)
$batch=($batch -split "`r?`n" | ForEach-Object {if($_ -match 'win32[\\/]blood\.c'){ $_.Replace('-w0','-w4 -we') }else{$_}}) -join "`r`n"
$path=Join-Path $stage 'build.cmd';$batch|Set-Content -LiteralPath $path -Encoding Ascii
& $env:ComSpec /d /c $path
if($LASTEXITCODE -ne 0){throw 'Isolated benchmark compilation failed.'}
