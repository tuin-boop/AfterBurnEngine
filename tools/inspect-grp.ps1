param([string]$GrpPath)
$ErrorActionPreference = 'Stop'
$taskRoot = Split-Path -Parent $PSScriptRoot
if (!$GrpPath) {
    $settings = Get-Content -LiteralPath (Join-Path $taskRoot 'local.settings.json') -Raw | ConvertFrom-Json
    $GrpPath = $settings.gameData.grpPath
}
$stream = [System.IO.File]::OpenRead($GrpPath)
$reader = New-Object System.IO.BinaryReader($stream)
try {
    if ($stream.Length -lt 16) { throw 'Truncated GRP header.' }
    $signature = [System.Text.Encoding]::ASCII.GetString($reader.ReadBytes(12))
    if ($signature -cne 'KenSilverman') { throw 'Invalid GRP signature.' }
    $count = $reader.ReadInt32()
    if ($count -lt 0 -or (16L + 16L * $count) -gt $stream.Length) {
        throw 'Invalid GRP directory length.'
    }
    $dataOffset = 16L + 16L * $count
    $entries = @{}
    for ($index = 0; $index -lt $count; $index++) {
        $name = [System.Text.Encoding]::ASCII.GetString($reader.ReadBytes(12)).TrimEnd([char]0)
        $size = $reader.ReadInt32()
        if (!$name -or $size -lt 0 -or ($dataOffset + $size) -gt $stream.Length) {
            throw "Invalid GRP entry at index $index."
        }
        if ($entries.ContainsKey($name)) { throw "Duplicate GRP entry: $name" }
        $entries[$name] = [pscustomobject]@{ name = $name; offset = $dataOffset; size = $size }
        $dataOffset += $size
    }
    if ($dataOffset -ne $stream.Length) { throw 'Unexpected bytes after GRP data.' }
    foreach ($required in 'GAME.CON','USER.CON','DEFS.CON','PALETTE.DAT','TABLES.DAT','TILES000.ART','E1L1.MAP') {
        if (!$entries.ContainsKey($required) -or $entries[$required].size -eq 0) {
            throw "Missing or empty required asset: $required"
        }
    }
    if ($entries['E1L1.MAP'].size -lt 4) { throw 'Truncated reference map.' }
    $stream.Position = $entries['E1L1.MAP'].offset
    $mapVersion = $reader.ReadInt32()
    $report = [ordered]@{
        grpPath = (Resolve-Path -LiteralPath $GrpPath).Path
        fileSize = $stream.Length
        sha256 = (Get-FileHash -LiteralPath $GrpPath -Algorithm SHA256).Hash
        entryCount = $count
        mapCount = @($entries.Keys | Where-Object { $_ -like '*.MAP' }).Count
        referenceMap = $entries['E1L1.MAP']
        referenceMapVersion = $mapVersion
        validation = 'Directory bounds, total size, unique names, and required assets passed.'
    }
    $report | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath (Join-Path $taskRoot 'local-data-report.json') -Encoding UTF8
    [pscustomobject]$report | Format-List
} finally {
    $reader.Dispose()
}
