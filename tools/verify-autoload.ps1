$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$playable=Join-Path $taskRoot 'build/playable'
$fixture=Join-Path $taskRoot ('build/verification/autoload-fixture-'+[guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Force (Join-Path $fixture 'autoload') | Out-Null
Copy-Item (Join-Path $playable 'AfterburnVoxelAutoload.exe') $fixture
$settings=Get-Content (Join-Path $taskRoot 'local.settings.json') -Raw | ConvertFrom-Json
$grp=$settings.gameData.grpPath
$model=[IO.File]::ReadAllBytes((Join-Path $playable 'voxels/0000.kvx'))
Add-Type -AssemblyName System.IO.Compression
Add-Type -AssemblyName System.IO.Compression.FileSystem
function Write-Pack($path,$bad){
 $zip=[IO.Compression.ZipFile]::Open($path,[IO.Compression.ZipArchiveMode]::Create)
 try {
  foreach($entry in @{'wrapper/duke3d.def'='include props.inc';'wrapper/props.inc'='voxel "model.kvx" { tile0 60 tile1 61 scale 0.5 rotate }'}.GetEnumerator()){
   $stream=$zip.CreateEntry($entry.Key).Open();$bytes=[Text.Encoding]::UTF8.GetBytes($entry.Value);$stream.Write($bytes,0,$bytes.Length);$stream.Dispose()
  }
  $stream=$zip.CreateEntry('wrapper/model.kvx').Open()
  $bytes=if($bad){[byte[]](1,2,3)}else{$model}
  $stream.Write($bytes,0,$bytes.Length);$stream.Dispose()
 } finally {$zip.Dispose()}
}
function Invoke-Import($expected){
 $start=[Diagnostics.ProcessStartInfo]::new((Join-Path $fixture 'AfterburnVoxelAutoload.exe'))
 $start.UseShellExecute=$false;$start.CreateNoWindow=$true;$start.Arguments='"'+$grp+'"'
 $child=[Diagnostics.Process]::Start($start)
 if(!$child.WaitForExit(30000)){$child.Kill();throw 'Autoload fixture timed out'}
 if($child.ExitCode -ne $expected){throw "Unexpected importer exit: $($child.ExitCode)"}
}
$autoload=Join-Path $fixture 'autoload'
Invoke-Import 1
Write-Pack (Join-Path $autoload '01-valid.zip') $false
Write-Pack (Join-Path $autoload '99-broken.zip') $true
Invoke-Import 0
$active=Get-Content (Join-Path $autoload 'active-voxels.txt') -Raw
$active=$active.Trim()
$rows=Get-Content (Join-Path $active 'tiles.txt')
if(($rows -join '|') -ne '60 0 32768 1|61 0 32768 1'){throw 'DEF tile range/scale/rotation mismatch'}
if((Get-FileHash (Join-Path $active '0000.kvx')).Hash -ne (Get-FileHash (Join-Path $playable 'voxels/0000.kvx')).Hash){throw 'Model bytes changed'}
if(!(Select-String -Quiet -Path (Join-Path $autoload 'autoload.log') -Pattern 'Ignored .*99-broken.zip')){throw 'Invalid pack not logged'}
Invoke-Import 0
if(!(Select-String -Quiet -Path (Join-Path $autoload 'autoload.log') -Pattern 'Reused cache')){throw 'Cache was not reused'}
Move-Item -LiteralPath (Join-Path $autoload '01-valid.zip') -Destination (Join-Path $fixture 'disabled-valid.zip')
Invoke-Import 1
if(Test-Path (Join-Path $autoload 'active-voxels.txt')){throw 'Removed pack left active selection'}
$folder=Join-Path $autoload 'folder'
New-Item -ItemType Directory -Force $folder | Out-Null
[IO.File]::WriteAllText((Join-Path $folder 'duke3d.def'),'voxel "model.kvx" { tile 60 }')
[IO.File]::WriteAllBytes((Join-Path $folder 'model.kvx'),$model)
Invoke-Import 0
Invoke-Import 0
if(!(Select-String -Quiet -Path (Join-Path $autoload 'autoload.log') -Pattern 'Reused cache for .*folder')){throw 'Extracted folder was not cached'}
@('empty_folder=pass','nested_zip_root=pass','active_def_include=pass','tile_range_scale_rotate=pass','model_bytes_unchanged=pass','invalid_pack_ignored=pass','cache_reused=pass','removed_pack_deactivated=pass','extracted_folder=pass','errors=0') | Set-Content (Join-Path $taskRoot 'build/verification/autoload-import-check.txt')
Get-Content (Join-Path $taskRoot 'build/verification/autoload-import-check.txt')
