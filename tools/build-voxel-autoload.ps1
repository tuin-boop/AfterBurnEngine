$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$framework=Join-Path $env:WINDIR 'Microsoft.NET/Framework/v4.0.30319'
$compiler=Join-Path $framework 'csc.exe'
$output=Join-Path $taskRoot 'build/playable'
& $compiler /nologo /target:winexe /optimize+ /platform:anycpu "/out:$output/AfterburnVoxelAutoload.exe" "/reference:$framework/System.IO.Compression.dll" "/reference:$framework/System.IO.Compression.FileSystem.dll" (Join-Path $taskRoot 'win32/voxel-autoload.cs')
if($LASTEXITCODE -ne 0){throw 'Voxel autoload helper compilation failed.'}
New-Item -ItemType Directory -Force (Join-Path $output 'autoload') | Out-Null
Copy-Item (Join-Path $taskRoot 'docs/AUTOLOAD.txt') (Join-Path $output 'autoload/README.txt') -Force
