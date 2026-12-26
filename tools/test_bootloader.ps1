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
    @{ Name = 'sim_cannot_write'; Options = @{ Target = 'FlashSim'; EnableFlashTest = $true; ConfirmReservedSector = $true; TestSectorAddress = 0x7E000 }; Error = 'only allowed' },
    @{ Name = 'protect_tail'; Options = @{ Target = 'RamFlashTest'; EnableFlashTest = $true; ConfirmReservedSector = $true; TestSectorAddress = 0x7F000 }; Error = 'dedicated' },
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

# 两组电脑测试均不访问 J-Link。第二组把真实地址映射到当前进程的私有内存。
Push-Location $root
try {
    & $HostCompiler -std=c99 -Wall -Wextra -Werror -Isrc -Itools/flash_sim -DBOOT_FLASH_SIMULATION=1 `
        tests/test_flash_sim.c src/boot_flash_test.c tools/flash_sim/flash_sim.c -o "$output/flash_sim.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build simulator' }
    & "$output/flash_sim.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Simulator failed' }
    & $HostCompiler -std=c99 -Wall -Wextra -Werror -Isrc -DBOOT_FLASH_TEST_ENABLE=1 `
        -DBOOT_FLASH_TEST_SECTOR_CONFIRMED=1 -DBOOT_FLASH_TEST_ADDRESS=0x7E000U `
        tests/test_flash_smoke_enabled.c src/boot_flash_test.c -o "$output/flash_enabled.exe"
    if ($LASTEXITCODE -ne 0) { throw 'Failed to build Flash protection tests' }
    foreach ($scenario in @('normal','unknown-data','app-b-present','retained','erase-error',
            'erase-readback-error','program-error','program-readback-error','program-tail-error','driver-verify-error')) {
        & "$output/flash_enabled.exe" $scenario
        if ($LASTEXITCODE -ne 0) { throw "Flash test failed: $scenario" }
    }
} finally { Pop-Location }
