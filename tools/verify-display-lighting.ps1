param([int[]]$Fixtures=@(100,268,871,872,966,1280,1289,502))
$ErrorActionPreference='Stop'
$taskRoot=Split-Path -Parent $PSScriptRoot
$output=Join-Path $taskRoot 'build/playable'
$artifacts=Join-Path $taskRoot 'build/verification'
$reports=[Collections.Generic.List[string]]::new()
foreach($fixture in $Fixtures){
    foreach($ambient in 1,0){
        $name="display-$fixture-$ambient"
        $start=[Diagnostics.ProcessStartInfo]::new((Join-Path $output 'TuinDukeEnhanced.exe'))
        $start.UseShellExecute=$false;$start.CreateNoWindow=$true
        foreach($entry in @{
            TUINDUKE_VERIFY='lighting';TUINDUKE_TEST_FRAMES='4';TUINDUKE_TEST_LIGHTS='1';
            TUINDUKE_TEST_FIXTURE=[string]$fixture;TUINDUKE_TEST_COLOR='1';TUINDUKE_TEST_BLOOM='0';
            TUINDUKE_TEST_MONSTERS='0';TUINDUKE_TEST_GPU='1';TUINDUKE_TEST_AMBIENT_ONLY=[string]$ambient
        }.GetEnumerator()){$start.EnvironmentVariables[$entry.Key]=$entry.Value}
        # Native flags use presence rather than a numeric value for ambient-only.
        if(!$ambient){$null=$start.EnvironmentVariables.Remove('TUINDUKE_TEST_AMBIENT_ONLY')}
        if($fixture -eq 502){$start.EnvironmentVariables['TUINDUKE_SECURITY_AUDIT']='1'}
        $process=[Diagnostics.Process]::Start($start)
        if(!$process.WaitForExit(30000)){$process.Kill();throw "$name timed out"}
        if($process.ExitCode -ne 0){throw "$name failed ($($process.ExitCode))"}
        Copy-Item (Join-Path $output 'presented-frame.bmp') (Join-Path $artifacts "$name.bmp") -Force
    }
    $before=[IO.File]::ReadAllBytes((Join-Path $artifacts "display-$fixture-1.bmp"))
    $after=[IO.File]::ReadAllBytes((Join-Path $artifacts "display-$fixture-0.bmp"))
    $offset=[BitConverter]::ToInt32($before,10);$width=[BitConverter]::ToInt32($before,18)
    $height=[Math]::Abs([BitConverter]::ToInt32($before,22));$bright=0;$hud=0
    for($y=0;$y -lt $height;$y++){for($x=0;$x -lt $width;$x++){
        $p=$offset+($y*$width+$x)*4
        $delta=[int]$after[$p]+$after[$p+1]+$after[$p+2]-$before[$p]-$before[$p+1]-$before[$p+2]
        if($delta -gt 0){$bright++}
        if($delta -ne 0 -and $y -ge $height*5/6){$hud++}
    }}
    if($bright -lt 32 -or $hud -ne 0){throw "Display $fixture failed: brighter=$bright HUD=$hud"}
    $report="Display $fixture : brighter_pixels=$bright HUD_changed=$hud (bloom disabled)"
    $reports.Add($report);Write-Output $report
}
$reports|Set-Content (Join-Path $artifacts 'display-lighting-check.txt')
