# Imports upstream Caelestia QML into the Windows port VERBATIM.
#
#   tools\import-upstream-qml.ps1 [-Upstream <repo root>] [-Force]
#
# - Copies components/, utils/, services/, daemons/, modules/ and shell.qml
#   byte-for-byte into caelestia-windows\qml\, keeping the directory layout so
#   every `qs.*` import URI resolves to the same module.
# - Records each file's SHA-256 in qml\PROVENANCE.json and renders the readable
#   qml\PROVENANCE.md.
# - Re-running never destroys port work: a destination whose hash no longer
#   matches the recorded import (i.e. it was adapted) is skipped and reported
#   unless -Force is given.
# - Directories whose platform shim does not exist yet are excluded and listed
#   as DEFERRED in the manifest, so nothing is silently dropped.
param(
    [string]$Upstream = (Resolve-Path "$PSScriptRoot\..\..").Path,
    [string[]]$Exclude = @('modules/lock', 'modules/areapicker', 'modules/windowinfo'),
    [switch]$Force
)

$ErrorActionPreference = 'Stop'
$port = (Resolve-Path "$PSScriptRoot\..").Path
$destination = Join-Path $port 'qml'
$manifestPath = Join-Path $destination 'PROVENANCE.json'
$trees = @('components', 'utils', 'services', 'daemons', 'modules')

$manifest = [ordered]@{}
if (Test-Path -LiteralPath $manifestPath) {
    $manifest = Get-Content -LiteralPath $manifestPath -Raw | ConvertFrom-Json -AsHashtable
}

function Get-Hash([string]$path) {
    return (Get-FileHash -LiteralPath $path -Algorithm SHA256).Hash.ToLower()
}

$imported = 0
$unchanged = 0
$skipped = @()
$missing = @()

$files = @()
foreach ($tree in $trees) {
    $files += Get-ChildItem -LiteralPath (Join-Path $Upstream $tree) -Recurse -File | Where-Object { $_.Extension -in '.qml', '.js' }
}
$files += Get-Item -LiteralPath (Join-Path $Upstream 'shell.qml')

foreach ($file in $files) {
    $relative = $file.FullName.Substring($Upstream.Length).TrimStart('\') -replace '\\', '/'
    if ($Exclude | Where-Object { $relative.StartsWith("$_/") }) { continue }

    $target = Join-Path $destination ($relative -replace '/', '\')
    $sourceHash = Get-Hash $file.FullName

    if (Test-Path -LiteralPath $target) {
        $targetHash = Get-Hash $target
        $recorded = $manifest[$relative]
        if ($targetHash -eq $sourceHash) {
            $unchanged++
            $manifest[$relative] = [ordered]@{ sha256 = $sourceHash; status = 'verbatim' }
            continue
        }
        if ($recorded -and $recorded.sha256 -ne $targetHash -and -not $Force) {
            # Adapted since import: keep the port's version.
            $skipped += $relative
            $manifest[$relative] = [ordered]@{ sha256 = $recorded.sha256; status = 'adapted' }
            continue
        }
    }

    New-Item -ItemType Directory -Force -Path (Split-Path -Parent $target) | Out-Null
    Copy-Item -LiteralPath $file.FullName -Destination $target -Force
    $imported++
    $manifest[$relative] = [ordered]@{ sha256 = $sourceHash; status = 'verbatim' }
}

# Report files that vanished upstream but still exist in the port.
$known = $files | ForEach-Object { $_.FullName.Substring($Upstream.Length).TrimStart('\') -replace '\\', '/' }
foreach ($key in @($manifest.Keys)) {
    if ($key -notin $known) { $missing += $key }
}

$manifest['upstream'] = (git -C $Upstream rev-parse HEAD).Trim()
$manifest['generated'] = (Get-Date).ToUniversalTime().ToString('yyyy-MM-ddTHH:mm:ssZ')
$manifest | ConvertTo-Json -Depth 4 | Set-Content -LiteralPath $manifestPath -Encoding utf8

$lines = @(
    '# Upstream QML provenance',
    '',
    "Imported verbatim from Caelestia Shell upstream commit ``$($manifest['upstream'])`` on $($manifest['generated']).",
    '',
    'Every file below is byte-identical to upstream unless its status says otherwise.',
    '',
    '| File | Status | Upstream SHA-256 |',
    '| --- | --- | --- |'
)
foreach ($key in $manifest.Keys | Where-Object { $_ -notin 'upstream', 'generated' } | Sort-Object) {
    $lines += "| ``$key`` | $($manifest[$key].status) | ``$($manifest[$key].sha256.Substring(0, 16))`` |"
}
$lines += ''
$lines += '## Deferred (no platform shim yet)'
$lines += ''
foreach ($dir in $Exclude) { $lines += "- ``$dir``" }
$lines | Set-Content -LiteralPath (Join-Path $destination 'PROVENANCE.md') -Encoding utf8

Write-Output "imported: $imported  unchanged: $unchanged  skipped(adapted): $($skipped.Count)  stale: $($missing.Count)"
$skipped | ForEach-Object { Write-Output "  skipped adapted: $_" }
$missing | ForEach-Object { Write-Output "  stale (gone upstream): $_" }
