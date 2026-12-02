param(
    [string]$HostCompiler = 'gcc',
    [string]$Python = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$output = Join-Path $root 'build_can/tests'
New-Item -ItemType Directory -Force -Path $output | Out-Null
$cases = @(
    @{ Name = 'isotp'; Sources = @('tests/test_isotp.c', 'src/isotp.c') },
    @{ Name = 'uds'; Sources = @('tests/test_uds.c', 'src/uds.c', 'src/isotp.c') },
    @{ Name = 'flash_disabled'; Sources = @('tests/test_boot_flash_test.c', 'src/boot_flash_test.c') }
)
foreach ($case in $cases) {
    $sources = @($case.Sources | ForEach-Object { Join-Path $root $_ })
    $exe = Join-Path $output ($case.Name + '.exe')
    & $HostCompiler -std=c99 -Wall -Wextra -Werror "-I$root/src" @sources -o $exe
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($case.Name)" }
    & $exe
    if ($LASTEXITCODE -ne 0) { throw "Test failed: $($case.Name)" }
    Write-Output "Passed: $($case.Name)"
}
if (-not $Python) { $Python = Join-Path $root 'host_pc/.venv/Scripts/python.exe' }
& $Python -m unittest discover -s "$root/tests" -p test_ram_elf.py -v
if ($LASTEXITCODE -ne 0) { throw 'RAM ELF tests failed' }

# 这些错误配置必须在编译前拒绝；没有选用任何实际测试扇区。
$guards = @(
    @{ Name = 'boot_target'; Options = @{ EnableFlashTest = $true }; Error = 'only allowed' },
    @{ Name = 'unconfirmed'; Options = @{ Target = 'RamFlashTest'; EnableFlashTest = $true }; Error = 'Confirm the reserved' },
    @{ Name = 'boot_address'; Options = @{ Target = 'RamFlashTest'; EnableFlashTest = $true; ConfirmReservedSector = $true }; Error = 'outside Boot' },
    @{ Name = 'disabled_address_selection'; Options = @{ Target = 'RamFlashTest'; ConfirmReservedSector = $true }; Error = 'default disabled' }
)
foreach ($guard in $guards) {
    $wasRejected = $false
    $buildOptions = $guard.Options
    try { & "$PSScriptRoot/build_learning.ps1" @buildOptions }
    catch {
        if ($_.Exception.Message -notmatch $guard.Error) { throw }
        $wasRejected = $true
    }
    if (-not $wasRejected) { throw "Unsafe configuration accepted: $($guard.Name)" }
    Write-Output "Guard passed: $($guard.Name)"
}
