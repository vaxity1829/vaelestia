# Configures (first run) and builds the shell with Ninja + MSVC 2022 + Qt 6.9.3.
# Usage: powershell -NoProfile -File tools\build.ps1 [-Reconfigure] [-Config Release]
param(
    [switch]$Reconfigure,
    [string]$Config = 'Release',
    [string]$Target,
    [string]$QtPrefix = 'C:\Qt\6.9.3\msvc2022_64'
)

$root = Split-Path -Parent $PSScriptRoot
$build = Join-Path $root 'build'
$log = Join-Path $build 'build.log'
$vcvars = 'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat'

if ($Reconfigure -and (Test-Path -LiteralPath $build)) {
    Remove-Item -LiteralPath $build -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $build | Out-Null

$configure = ''
if (-not (Test-Path -LiteralPath (Join-Path $build 'CMakeCache.txt'))) {
    $configure = "cmake -S `"$root`" -B `"$build`" -G Ninja -DCMAKE_BUILD_TYPE=$Config -DCMAKE_PREFIX_PATH=$QtPrefix && "
}

$targets = if ($Target) { "--target $Target -- -k 0" } else { '-- -k 0' }
cmd /c "call `"$vcvars`" >nul 2>&1 && $configure cmake --build `"$build`" $targets" 2>&1 |
    Out-File -LiteralPath $log -Encoding utf8

$lines = Get-Content -LiteralPath $log
$failed = $lines | Select-String -Pattern '^FAILED'
$errors = $lines | Select-String -Pattern 'error C\d+|fatal error|LNK\d{4}|Parse error|CMake Error|ninja: build stopped'
if ($failed -or $errors) {
    Write-Output 'BUILD FAILED'
    $failed | Select-Object -First 10 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(200, $_.Line.Length)) }
    $errors | Select-Object -First 40 | ForEach-Object { $_.Line.Substring(0, [Math]::Min(230, $_.Line.Length)) }
    exit 1
}

$lines | Where-Object { $_ -match 'Linking|ninja:' } | Select-Object -Last 3
exit 0
