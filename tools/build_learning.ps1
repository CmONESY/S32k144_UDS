param(
    [string]$Compiler = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_v9.2/gcc-9.2-arm32-eabi/bin/arm-none-eabi-gcc.exe',
    [ValidateSet('Boot', 'PhotoDemo', 'RamFlashTest', 'FlashSim')]
    [string]$Target = 'Boot',
    [uint32]$TestSectorAddress = 0,
    [switch]$EnableFlashTest,
    [switch]$ConfirmReservedSector,
    [string]$Python = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$sim = $Target -eq 'FlashSim'
$ramTest = $Target -in @('RamFlashTest', 'FlashSim')
$photo = $Target -eq 'PhotoDemo'
# 演示固件单独输出，保留正常 Boot 的 ELF、HEX 和 BIN。
$output = Join-Path $root $(if ($photo) { 'outputs/boot_photo' } elseif ($sim) { 'build_flash_sim' } elseif ($ramTest) { 'build_flash_ram' } else { 'build_can' })
if (-not (Test-Path -LiteralPath $Compiler)) { throw "Compiler not found: $Compiler" }
if ($Target -ne 'RamFlashTest' -and ($EnableFlashTest -or $ConfirmReservedSector -or $TestSectorAddress -ne 0)) {
    throw 'Flash-test options are only allowed for -Target RamFlashTest.'
}
if ($EnableFlashTest) {
    if (-not $ConfirmReservedSector) { throw 'Confirm the reserved sector before enabling Flash tests.' }
    if ($TestSectorAddress -lt 0x45000 -or $TestSectorAddress -gt 0x7F000 -or
        ($TestSectorAddress % 4096) -ne 0) { throw 'Test sector must be aligned in App B, outside Boot and App A.' }
    if ($TestSectorAddress -ne 0x7E000) { throw 'Only the dedicated 0x7E000 test sector is allowed.' }
} elseif ($ConfirmReservedSector -or $TestSectorAddress -ne 0) {
    throw 'Do not select a sector in the default disabled build.'
}
New-Item -ItemType Directory -Force -Path $output | Out-Null
if ($ramTest) {
    # 失败构建不能留下旧的“已通过”报告，避免把新 ELF 和旧地址表混用。
    foreach ($reportName in @('ram_layout.json', 'test_config.json')) {
        $reportPath = Join-Path $output $reportName
        if (Test-Path -LiteralPath $reportPath) { Remove-Item -LiteralPath $reportPath }
    }
}

# Build the same local source folders used by the IDE, without generated makefiles.
# 与 Debug_FLASH 的 Source Location 一致，避免重复编译配置工具复制的驱动。
$projectSdk = Join-Path $root 'SDK/S32K144_SDK_4.0.1'
$sources = @(Get-ChildItem "$root/src", "$root/board", $projectSdk -Recurse -Filter *.c)
if ($ramTest) {
    # 独立验证入口不启动 Boot/CAN/EEE；保留所有 SDK 源码，再由链接器删除未引用项。
    $sources = @($sources | Where-Object {
        $_.DirectoryName -ne (Join-Path $root 'src') -or $_.Name -in @('boot_flash.c', 'boot_flash_test.c')
    })
    $sources += Get-Item "$root/tools/flash_ram/main.c"
    if ($sim) {
        # 模拟版在链接前就排除真实 FTFC 驱动。
        $sources = @($sources | Where-Object { $_.Name -ne 'boot_flash.c' })
        $sources += Get-Item "$root/tools/flash_sim/flash_sim.c"
    }
}
$sources += Get-Item "$root/Project_Settings/Startup_Code/startup_S32K144.S"
$headers = @(Get-ChildItem "$root/src", "$root/board", $projectSdk -Recurse -Filter *.h |
    ForEach-Object DirectoryName | Sort-Object -Unique)
$flags = @('-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
    '-DCPU_S32K144HFT0VLLT', '-DCPU_S32K144', '-O1', '-g3', '-ffunction-sections',
    '-fdata-sections', '-fshort-enums', '-fno-jump-tables', '-funsigned-char', '-fno-common', '-Wall', '-Wextra')
# 与当前 IDE 的 GCC 9.2 / -O1 / newlib 配置对齐；不会扩大 Boot 的32 KiB分区。
$compilerRoot = Split-Path (Split-Path $Compiler -Parent) -Parent
$newlib = Join-Path $compilerRoot 'arm-none-eabi/newlib'
if (Test-Path -LiteralPath $newlib) { $flags += "--sysroot=$newlib" }
if ($photo) { $flags += '-DBOOT_PHOTO_DEMO=1' }
if ($sim) { $flags += @('-DBOOT_FLASH_SIMULATION=1', "-I$root/tools/flash_sim") }
if ($ramTest -and $EnableFlashTest) {
    $flags += '-DBOOT_FLASH_TEST_ENABLE=1'
    $flags += '-DBOOT_FLASH_TEST_SECTOR_CONFIRMED=1'
    $flags += ('-DBOOT_FLASH_TEST_ADDRESS=0x{0:X8}U' -f $TestSectorAddress)
}
foreach ($header in $headers) { $flags += "-I$header" }
# The original project uses additional headers from its installed SDK.
$sdk = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1'
$flags += "-I$sdk/platform/drivers/inc"
$flags += "-I$sdk/platform/drivers/src/clock/S32K1xx"
$objects = @()
foreach ($source in $sources) {
    $relative = $source.FullName.Substring($root.Length + 1) -replace '[\\/]', '_'
    $obj = Join-Path $output ($relative + '.o')
    & $Compiler @flags -c $source.FullName -o $obj
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($source.FullName)" }
    $objects += $obj
}
$imageName = if ($photo) { 'BootPhoto' } elseif ($sim) { 'FlashSim' } elseif ($ramTest) { 'FlashRamTest' } else { 'Test' }
$linker = if ($ramTest) { 'S32K144_64_ram.ld' } else { 'S32K144_64_flash.ld' }
$elf = Join-Path $output "$imageName.elf"
$linkFlags = @()
# 与 S32DS 一致，按段对齐。
$linkFlags += '-Wl,-n'
& $Compiler @flags @objects -nostartfiles --specs=nano.specs --specs=nosys.specs `
    "-T$root/Project_Settings/Linker_Files/$linker" `
    '-Wl,--gc-sections' "-Wl,-Map=$output/$imageName.map" @linkFlags -o $elf
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& (Join-Path (Split-Path $Compiler -Parent) 'arm-none-eabi-size.exe') $elf
if ($LASTEXITCODE -ne 0) { throw 'Size check failed' }
if (-not $ramTest) {
    $copy = Join-Path (Split-Path $Compiler -Parent) 'arm-none-eabi-objcopy.exe'
    & $copy -O ihex $elf "$output/$imageName.hex"
    if ($LASTEXITCODE -ne 0) { throw 'HEX export failed' }
    & $copy -O binary --gap-fill 0xFF $elf "$output/$imageName.bin"
    if ($LASTEXITCODE -ne 0) { throw 'BIN export failed' }
}
if ($sim) {
    $symbols = & (Join-Path (Split-Path $Compiler -Parent) 'arm-none-eabi-nm.exe') $elf
    if ($LASTEXITCODE -ne 0 -or ($symbols -match 'flash_launch_from_sram|flash_command|boot_metadata_') -or
        -not ($symbols -match ' g_flash_sim_sector$') -or -not ($symbols -match ' flash_sim_result$')) {
        throw 'Simulation isolation check failed. Do not run this ELF.'
    }
}
if ($ramTest) {
    if (-not $Python) { $Python = Join-Path $root 'host_pc/.venv/Scripts/python.exe' }
    if (-not (Test-Path -LiteralPath $Python)) { throw 'Pass -Python with a working Python 3 interpreter to verify the RAM ELF.' }
    & $Python "$PSScriptRoot/verify_ram_elf.py" $elf --json "$output/ram_layout.json"
    if ($LASTEXITCODE -ne 0) { throw 'RAM ELF verification failed. Do not load this image.' }
    $config = [ordered]@{
        elf_sha256 = (Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash.ToLowerInvariant()
        flash_test_enabled = [bool]$EnableFlashTest
        simulation = $sim
        sector_start = $null
        erase_end_exclusive = $null
        program_end_exclusive = $null
        loaded_to_board = $false
        automatic_flash_operation = $false
        trigger = 'KEY1 release / g_flash_ram_request=1; request=2 erases only the known test pattern; request=3 is read-only'
        protected_flash = @('[0x00000000,0x00008000) Boot', '[0x00008000,0x00044000) App A')
        app_b_vector_must_be_blank = $true
    }
    if ($sim) {
        $config.trigger = 'Automatic SRAM simulation on startup. KEY1 release repeats it. No physical Flash commands.'
        $config.protected_flash = @('[0x00000000,0x00080000) entire PFlash')
        $config.app_b_vector_must_be_blank = $null
    } elseif ($EnableFlashTest) {
        $config.sector_start = '0x{0:X8}' -f $TestSectorAddress
        $config.erase_end_exclusive = '0x{0:X8}' -f ($TestSectorAddress + 4096)
        $config.program_end_exclusive = '0x{0:X8}' -f ($TestSectorAddress + 8)
        $config.program_bytes = '12 34 56 78 9A BC DE F0'
    }
    $config | ConvertTo-Json | Set-Content (Join-Path $output 'test_config.json')
    if ($sim) { Write-Output 'FlashSim: SRAM simulation enabled. Physical Flash commands excluded.' }
    elseif (-not $EnableFlashTest) { Write-Output 'Flash test DISABLED; no test sector selected.' }
}
Write-Output "Built: $elf"
