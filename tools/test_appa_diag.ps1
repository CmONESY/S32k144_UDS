param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '../../APPA'),
    [string]$HostCompiler = 'D:/mingw32/bin/gcc.exe'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$project = (Resolve-Path -LiteralPath $ProjectRoot).Path
$output = Join-Path $root 'outputs/appa-diag-tests'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$cases = @(
    @{ Name = 'isotp'; Sources = @("$root/tests/test_isotp.c", "$project/src/isotp.c") },
    @{ Name = 'uds'; Sources = @("$root/tests/test_uds.c", "$project/src/uds.c", "$project/src/isotp.c") },
    @{ Name = 'app_diag'; Sources = @("$root/tests/test_app_diag.c", "$project/src/app_diag.c", "$project/src/uds.c", "$project/src/isotp.c") }
)
foreach ($case in $cases) {
    $exe = Join-Path $output ($case.Name + '.exe')
    & $HostCompiler -std=c99 -Wall -Wextra -Werror "-I$root/tests/app_diag_fakes" `
        "-I$project/src" @($case.Sources) -o $exe
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($case.Name)" }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw "Test failed: $($case.Name)" }
    Write-Output "Passed: $($case.Name)"
}
& (Join-Path $output 'app_diag.exe') init-error
if ($LASTEXITCODE -ne 0) { throw 'App CAN initialization failure test failed' }
& (Join-Path $output 'app_diag.exe') no-sosc
if ($LASTEXITCODE -ne 0) { throw 'App SOSC readiness test failed' }
