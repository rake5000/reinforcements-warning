[CmdletBinding()]
param([string]$Zig='zig',[string]$GameFolder,[string]$Symtest)
$ErrorActionPreference='Stop'
if ([bool]$GameFolder -ne [bool]$Symtest) { throw 'Supply both -GameFolder and -Symtest for offline loader validation.' }
$source=Join-Path $PSScriptRoot 'reinforcement_zones'
$output=Join-Path $PSScriptRoot 'build'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$binary=Join-Path $output 'Rake5000ReinforcementOverlay.dll'
$test=Join-Path $output 'test_native_overlay.exe'
& $Zig cc -shared -target x86_64-windows-gnu -O2 -Wall -Wextra -Werror (Join-Path $source 'native_plugin.c') -o $binary -luser32
if ($LASTEXITCODE -ne 0) { throw 'Native overlay build failed.' }
& $Zig cc -target x86_64-windows-gnu -O0 -Wall -Wextra -Werror (Join-Path $source 'test_native_overlay.c') -o $test -luser32
if ($LASTEXITCODE -ne 0) { throw 'Native overlay test build failed.' }
& $test
if ($LASTEXITCODE -ne 0) { throw 'Native overlay tests failed.' }
if ($Symtest) {
    & $Symtest $GameFolder $binary
    if ($LASTEXITCODE -ne 0) { throw 'Offline loader validation failed.' }
}

$settingsIcons=Join-Path $output 'package/textures/gui'
New-Item -ItemType Directory -Force -Path $settingsIcons | Out-Null
foreach ($state in 'normal','hover') {
    Copy-Item -LiteralPath (Join-Path $PSScriptRoot "package/textures/gui/rw_settings_$state.tga") -Destination $settingsIcons -Force
}
