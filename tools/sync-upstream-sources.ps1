# Copies the platform-independent parts of the upstream Caelestia plugin into
# caelestia-windows/src. Linux-only modules (plugin/src/Caelestia/Services) are
# deliberately skipped; they are replaced by src/services (Caelestia.Windows).
#
# NOTE: the copied files are *adapted* in place afterwards (MSVC fixes, Windows
# paths). Re-running this script overwrites those adaptations, so only use it
# when picking up a new upstream commit and re-apply the adaptations after.
param(
    [string]$UpstreamRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path,
    [string]$ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..')).Path
)

$ErrorActionPreference = 'Stop'

$plugin = Join-Path $UpstreamRoot 'plugin'
$src = Join-Path $plugin 'src\Caelestia'
$out = Join-Path $ProjectRoot 'src'

function Copy-Tree([string]$from, [string]$to) {
    New-Item -ItemType Directory -Force -Path $to | Out-Null
    Copy-Item -Path (Join-Path $from '*') -Destination $to -Recurse -Force
    # Upstream build files are replaced by the port's CMakeLists
    Get-ChildItem -Path $to -Filter 'CMakeLists.txt' -Recurse | Remove-Item -Force
}

function Copy-Files([string[]]$files, [string]$to) {
    New-Item -ItemType Directory -Force -Path $to | Out-Null
    foreach ($file in $files) {
        Copy-Item -Path (Join-Path $src $file) -Destination $to -Force
    }
}

Copy-Tree (Join-Path $src 'Config') (Join-Path $out 'config')
Copy-Tree (Join-Path $src 'Settings') (Join-Path $out 'settings')
Copy-Tree (Join-Path $src 'State') (Join-Path $out 'state')
Copy-Tree (Join-Path $src 'Blobs') (Join-Path $out 'blobs')
Copy-Tree (Join-Path $src 'Components') (Join-Path $out 'components')
Copy-Tree (Join-Path $src 'Models') (Join-Path $out 'models')
Copy-Tree (Join-Path $src 'Images') (Join-Path $out 'images')
Copy-Tree (Join-Path $src 'Shaders') (Join-Path $out 'shaders')
Copy-Tree (Join-Path $src 'I18n') (Join-Path $out 'i18n')
Copy-Tree (Join-Path $src 'Multimedia') (Join-Path $out 'multimedia')
Copy-Tree (Join-Path $plugin 'include\util') (Join-Path $out 'util')
Copy-Tree (Join-Path $plugin '3rdparty\rgbcx') (Join-Path $ProjectRoot '3rdparty\rgbcx')
Get-ChildItem -Path (Join-Path $ProjectRoot '3rdparty\rgbcx') -Filter 'CMakeLists.txt' | Remove-Item -Force

# qalculator.cpp depends on libqalculate and is reimplemented natively in the port
Copy-Files @('cutils.*', 'circularbuffer.*', 'requests.*', 'toaster.*', 'qalculator.hpp') (Join-Path $out 'core')

Write-Host 'Upstream sources synced. Remember to re-apply MSVC/Windows adaptations.'
