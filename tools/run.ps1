# Runs the built shell and captures its log in build\run.log.
# Usage: powershell -NoProfile -File tools\run.ps1 [-Seconds 3] [-Stay] [-AppBar]
#   -Stay    keep running until closed (default: exit after about 3 s)
#   -AppBar  reserve desktop space like the real shell (off for test runs)
param(
    [int]$Seconds = 15,
    [switch]$Stay,
    [switch]$AppBar,
    [string]$Grab, # folder to save images of the shell's windows into
    [string]$Call, # IPC function to invoke after start, e.g. drawers.toggle:launcher
    [string]$QtPrefix = 'C:\Qt\6.9.3\msvc2022_64'
)

$build = Join-Path (Split-Path -Parent $PSScriptRoot) 'build'
$log = Join-Path $build 'run.log'
$exe = Join-Path $build 'vaelestia-shell.exe'

$env:PATH = "$QtPrefix\bin;$env:PATH"
$env:QT_FORCE_STDERR_LOGGING = '1'
if (-not $AppBar) { $env:CAELESTIA_NO_APPBAR = '1' }

$options = @{ FilePath = $exe; RedirectStandardError = $log; PassThru = $true; WorkingDirectory = $build }
$arguments = @()
if (-not $Stay) { $arguments += '--auto-close' }
if ($Grab) { $arguments += '--grab', "`"$Grab`"" }
if ($Call) { $arguments += '--call', $Call }
if ($arguments) { $options.ArgumentList = $arguments }
$process = Start-Process @options

if ($Stay) {
    Write-Output "Running as process $($process.Id); log: $log"
    exit 0
}

$handle = $process.Handle # keeps ExitCode readable after exit
if (-not $process.WaitForExit($Seconds * 1000)) {
    Stop-Process -Id $process.Id -Force
    Write-Output "Did not exit within $Seconds s; stopped."
}
Write-Output "Exit code: $($process.ExitCode)"
Get-Content -LiteralPath $log
