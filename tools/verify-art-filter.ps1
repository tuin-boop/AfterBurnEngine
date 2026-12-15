$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$benchmark=Join-Path $PSScriptRoot 'benchmark-playable.ps1'
$shared=@{GPU=$true;Frames=4;Width=1280;Height=720;CompactHUD=$true;Weapon=3;Bloom=0;RoomContrast=0}
& $benchmark @shared -Name art-check-off | Out-Null
& $benchmark @shared -Name art-check-on -TextureFilter -VideoAudit | Out-Null
& $benchmark @shared -Name art-check-small-cache -TextureFilter -ArtCacheMB 2 -ArtClockWrap | Out-Null
& $benchmark @shared -Name art-check-missing-cache -TextureFilter -MissingArtCache | Out-Null
& $benchmark @shared -Name art-check-nearest-world -NearestArt -ArtScope 1 | Out-Null
& $benchmark @shared -Name art-check-nearest-ui -NearestArt -ArtScope 2 | Out-Null
& python (Join-Path $PSScriptRoot 'verify-art-projection.py')
if($LASTEXITCODE -ne 0){throw 'Source-art projection/cache verification failed'}
& python (Join-Path $PSScriptRoot 'verify-source-art.py')
if($LASTEXITCODE -ne 0){throw 'HQ4x source cache reference failed'}
