# Makes Vaelestia-Setup.exe: one file that installs Vaelestia on a PC with
# neither Qt nor the C++ runtime on it.
# Usage: powershell -NoProfile -ExecutionPolicy Bypass -File tools\installer.ps1
#   -SkipPackage  pack the dist\ folder as it is, without building first
#   -Output       where to write it (default: dist-setup\Vaelestia-Setup.exe)
param(
    [switch]$SkipPackage,
    [string]$Output,
    [string]$QtPrefix = 'C:\Qt\6.9.3\msvc2022_64'
)

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build'
$dist = Join-Path $root 'dist'
$payload = Join-Path $build 'setup-payload'
if (-not $Output) { $Output = Join-Path $root 'dist-setup\Vaelestia-Setup.exe' }

if (-not $SkipPackage) {
    powershell -NoProfile -ExecutionPolicy Bypass -File (Join-Path $PSScriptRoot 'package.ps1') -QtPrefix $QtPrefix | Select-Object -Last 1
    if ($LASTEXITCODE -ne 0) { exit 1 }
}

if (Test-Path $payload) { Remove-Item -Recurse -Force $payload }
robocopy $dist $payload /E /XF *.stale vc_redist*.exe /NFL /NDL /NJH /NJS /NP | Out-Null
if ($LASTEXITCODE -ge 8) { Write-Error "Could not copy $dist"; exit 1 }

# The C++ runtime beside the program, so that nothing has to be installed first.
$runtime = Get-ChildItem 'C:\Program Files\Microsoft Visual Studio\2022\*\VC\Redist\MSVC\*\x64\Microsoft.VC14*.CRT' -Directory |
    Sort-Object FullName | Select-Object -Last 1
if (-not $runtime) { Write-Error 'The Visual C++ runtime to ship was not found.'; exit 1 }
Copy-Item (Join-Path $runtime.FullName '*.dll') $payload

$stub = Join-Path $build 'setup-stub.exe'
Copy-Item (Join-Path $build 'setup-tools\cleanup.exe') (Join-Path $payload 'vaelestia-cleanup.exe')

New-Item -ItemType Directory -Force (Split-Path -Parent $Output) | Out-Null
if (Test-Path $Output) { Remove-Item -Force $Output }
$packing = Start-Process (Join-Path $build 'setup-tools\packer.exe') -ArgumentList "`"$payload`"", "`"$stub`"", "`"$Output`"" -Wait -PassThru
if ($packing.ExitCode -ne 0) { Write-Error "Packing failed (code $($packing.ExitCode))."; exit 1 }
Write-Output ('Ready: {0} ({1:N0} MB)' -f $Output, ((Get-Item $Output).Length / 1MB))
