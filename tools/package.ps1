# Builds the shell and gathers everything it needs into dist\, so it runs by
# double-click without Qt on PATH.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\package.ps1 [-Shortcut]
#   -Shortcut  also add "Vaelestia Shell" to your Start menu
param(
    [switch]$Shortcut,
    [string]$QtPrefix = 'C:\Qt\6.9.3\msvc2022_64'
)

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build'
$dist = Join-Path $root 'dist'

powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'build.ps1') -QtPrefix $QtPrefix | Select-Object -Last 1
if ($LASTEXITCODE -ne 0 -or (Select-String -Path (Join-Path $build 'build.log') -Pattern 'error C\d+|error LNK\d+|ninja: build stopped' -Quiet)) { Write-Error "Build failed; see $build\build.log"; exit 1 }

# A running copy holds its own files open.
$running = Get-Process vaelestia-shell, vaelestia-host, caelestia-shell, caelestia-host -ErrorAction SilentlyContinue | Where-Object { $_.Path -like "$dist\*" }
if ($running) { Write-Error 'Quit Vaelestia Shell (tray icon) first.'; exit 1 }

if (Test-Path $dist) {
    Remove-Item -Recurse -Force $dist -ErrorAction SilentlyContinue
    # A crashed copy can linger as a dead process, its files still held until
    # Windows restarts. Those cannot be deleted, but they can be moved aside.
    Get-ChildItem $dist -Recurse -File -Include *.dll, *.exe -ErrorAction SilentlyContinue | ForEach-Object {
        Rename-Item $_.FullName ('{0}.{1}.stale' -f $_.Name, [Guid]::NewGuid().ToString('N').Substring(0, 8))
    }
}
New-Item -ItemType Directory -Force $dist | Out-Null
foreach ($file in 'vaelestia-shell.exe', 'nmcli.exe', 'caelestia.exe', 'ddcutil.exe', 'vaelestia-host.exe', 'focus.exe',
    'vaelestia-corners.exe', 'vaelestia-corners-hook.dll') {
    Copy-Item (Join-Path $build $file) $dist
}
# Rust Edition, where Rust was there to build it.
$rust = Join-Path $build 'vaelestia-visualiser.exe'
if (Test-Path $rust) { Copy-Item $rust $dist }
Copy-Item (Join-Path $build 'assets') $dist -Recurse

& "$QtPrefix\bin\windeployqt.exe" --release --no-translations --compiler-runtime `
    --qmldir (Join-Path $root 'qml') --qmldir (Join-Path $root 'shims') --qmldir (Join-Path $root 'src') `
    (Join-Path $dist 'vaelestia-shell.exe') | Out-File (Join-Path $build 'deploy.log')
if ($LASTEXITCODE -ne 0) { Write-Error "windeployqt failed; see $build\deploy.log"; exit 1 }

if ($Shortcut) {
    $link = Join-Path ([Environment]::GetFolderPath('Programs')) 'Vaelestia Shell.lnk'
    $item = (New-Object -ComObject WScript.Shell).CreateShortcut($link)
    $item.TargetPath = Join-Path $dist 'vaelestia-shell.exe'
    $item.WorkingDirectory = $dist
    $item.Save()
    Write-Output "Start menu shortcut: $link"
}
Write-Output "Ready: $dist\vaelestia-shell.exe"
