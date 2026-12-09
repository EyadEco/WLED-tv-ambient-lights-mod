# Builds and runs the host unit tests for usermods/tv_ambilight/core with any g++ (MinGW on Windows, gcc on Linux).
$ErrorActionPreference = "Stop"
$root = Resolve-Path "$PSScriptRoot\..\.."
$core = Join-Path $root "usermods\tv_ambilight\core"
$out  = Join-Path $PSScriptRoot "build"
New-Item -ItemType Directory -Force $out | Out-Null
$exe  = Join-Path $out "test_core.exe"
$src  = @(Join-Path $PSScriptRoot "test_core.cpp") + (Get-ChildItem "$core\*.cpp" | ForEach-Object { $_.FullName })
& g++ -std=c++17 -O1 -Wall -Wextra -Werror -I $core -o $exe @src
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }
& $exe
exit $LASTEXITCODE
