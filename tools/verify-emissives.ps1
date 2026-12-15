$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
& python (Join-Path $PSScriptRoot 'audit-emissives.py')
if($LASTEXITCODE -ne 0){throw 'ART audit failed'}
$output=Join-Path $taskRoot 'build/playable'
$start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
$start.UseShellExecute=$false;$start.CreateNoWindow=$true
foreach($entry in @{TUINDUKE_VERIFY='lighting';TUINDUKE_TEST_FRAMES='4';TUINDUKE_TEST_LIGHTS='1';TUINDUKE_EMITTER_AUDIT='1';TUINDUKE_TEST_BLOOM='0';TUINDUKE_TEST_MONSTERS='0'}.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
$process=[Diagnostics.Process]::Start($start)
if(!$process.WaitForExit(30000)){$process.Kill();throw 'Emitter runtime audit timed out'}
if($process.ExitCode -ne 0){throw "Emitter runtime audit failed ($($process.ExitCode))"}
foreach($file in 'emitter-state-check.txt','emitter-live-check.txt','display-source-check.txt'){
    $result=Get-Content (Join-Path $output $file) -Raw
    if($result -notmatch 'errors=0'){throw $result};Write-Output $result
}
$frames=Import-Csv (Join-Path $output 'emitter-frames.csv')
$rules=Get-Content (Join-Path $taskRoot 'config/texture-lights.csv')|Where-Object {$_ -and ! $_.StartsWith('#')}
foreach($line in $rules){$base=($line -split ',')[0];if(!($frames|Where-Object base -eq $base)){throw "Missing emission family $base"}}
foreach($pair in @(@(100,16),@(1280,9),@(1289,4),@(1298,8),@(1306,6),@(3370,3),@(4120,3),@(4123,2),@(4125,2),@(260,3),@(1009,3))){
    if(@($frames|Where-Object base -eq $pair[0]).Count -ne $pair[1]){throw "Missing animation frames for $($pair[0])"}
}
$artifacts=Join-Path $taskRoot 'build/verification'
$sources=Import-Csv (Join-Path $output 'display-source-check.csv')
foreach($item in @(@(268,63,-35840,-25600),@(966,56,-38912,-30720),@(872,58,-38912,-30720))){
    $match=@($sources|Where-Object { [int]$_.tile -eq $item[0] -and [int]$_.sector -eq $item[1] -and [double]$_.z -gt $item[2] -and [double]$_.z -lt $item[3] })
    if(!$match.Count){throw "Light was outside the actual visible display band: $($item[0])"}
}
foreach($file in 'emitter-state-check.txt','emitter-live-check.txt','emitter-frames.csv','display-source-check.txt','display-source-check.csv'){Copy-Item (Join-Path $output $file) (Join-Path $artifacts $file) -Force}
Write-Output "Verified $($rules.Count) emitter families and $($frames.Count) frame states; dominant color, live spill and dark/broken states passed."
