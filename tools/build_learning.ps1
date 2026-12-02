param(
    [string]$Compiler = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_b1620/gcc-6.3-arm32-eabi/bin/arm-none-eabi-gcc.exe',
    [ValidateSet('Boot', 'RamFlashTest')]
    [string]$Target = 'Boot',
    [uint32]$TestSectorAddress = 0,
    [switch]$EnableFlashTest,
    [switch]$ConfirmReservedSector,
    [string]$Python = ''
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$ramTest = $Target -eq 'RamFlashTest'
$output = Join-Path $root $(if ($ramTest) { 'build_flash_ram' } else { 'build_can' })
if (-not (Test-Path -LiteralPath $Compiler)) { throw "Compiler not found: $Compiler" }
if (-not $ramTest -and ($EnableFlashTest -or $ConfirmReservedSector -or $TestSectorAddress -ne 0)) {
    throw 'Flash-test options are only allowed for -Target RamFlashTest.'
}
if ($EnableFlashTest) {
    if (-not $ConfirmReservedSector) { throw 'Confirm the reserved sector before enabling Flash tests.' }
    if ($TestSectorAddress -lt 0x8000 -or $TestSectorAddress -gt 0x7F000 -or
        ($TestSectorAddress % 4096) -ne 0) { throw 'Test sector must be one aligned App sector outside Boot.' }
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
$sources = @(Get-ChildItem "$root/src", "$root/board", "$root/SDK" -Recurse -Filter *.c)
if ($ramTest) {
    # 独立验证入口不启动 Boot/CAN/EEE；保留所有 SDK 源码，再由链接器删除未引用项。
    $sources = @($sources | Where-Object {
        $_.DirectoryName -ne (Join-Path $root 'src') -or $_.Name -in @('boot_flash.c', 'boot_flash_test.c')
    })
    $sources += Get-Item "$root/tools/flash_ram/main.c"
}
$sources += Get-Item "$root/Project_Settings/Startup_Code/startup_S32K144.S"
$headers = @(Get-ChildItem "$root/src", "$root/board", "$root/SDK" -Recurse -Filter *.h |
    ForEach-Object DirectoryName | Sort-Object -Unique)
$flags = @('-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
    '-DCPU_S32K144HFT0VLLT', '-DCPU_S32K144', '-O1', '-g3', '-ffunction-sections',
    '-fdata-sections', '-fshort-enums', '-fno-jump-tables', '-funsigned-char', '-fno-common', '-Wall', '-Wextra')
# 与 IDE 的 GCC 6.3 / -O1 / newlib 配置对齐；不会扩大 Boot 的 32 KiB 分区。
$compilerRoot = Split-Path (Split-Path $Compiler -Parent) -Parent
$newlib = Join-Path $compilerRoot 'arm-none-eabi/newlib'
if (Test-Path -LiteralPath $newlib) { $flags += "--sysroot=$newlib" }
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
$imageName = if ($ramTest) { 'FlashRamTest' } else { 'Test' }
$linker = if ($ramTest) { 'S32K144_64_ram.ld' } else { 'S32K144_64_flash.ld' }
$elf = Join-Path $output "$imageName.elf"
$linkFlags = @()
if ($ramTest) {
    # 关闭宿主页对齐，否则 ELF 头会把首个 PT_LOAD 向下扩到不存在的 SRAM。
    $linkFlags += '-Wl,-n'
}
& $Compiler @flags @objects -nostartfiles --specs=nano.specs --specs=nosys.specs `
    "-T$root/Project_Settings/Linker_Files/$linker" `
    '-Wl,--gc-sections' "-Wl,-Map=$output/$imageName.map" @linkFlags -o $elf
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& (Join-Path (Split-Path $Compiler -Parent) 'arm-none-eabi-size.exe') $elf
if ($LASTEXITCODE -ne 0) { throw 'Size check failed' }
if ($ramTest) {
    if (-not $Python) { $Python = Join-Path $root 'host_pc/.venv/Scripts/python.exe' }
    if (-not (Test-Path -LiteralPath $Python)) { throw 'Pass -Python with a working Python 3 interpreter to verify the RAM ELF.' }
    & $Python "$PSScriptRoot/verify_ram_elf.py" $elf --json "$output/ram_layout.json"
    if ($LASTEXITCODE -ne 0) { throw 'RAM ELF verification failed. Do not load this image.' }
    $config = [ordered]@{
        elf_sha256 = (Get-FileHash -LiteralPath $elf -Algorithm SHA256).Hash.ToLowerInvariant()
        flash_test_enabled = [bool]$EnableFlashTest
        sector_start = $null
        erase_end_exclusive = $null
        program_end_exclusive = $null
        loaded_to_board = $false
    }
    if ($EnableFlashTest) {
        $config.sector_start = '0x{0:X8}' -f $TestSectorAddress
        $config.erase_end_exclusive = '0x{0:X8}' -f ($TestSectorAddress + 4096)
        $config.program_end_exclusive = '0x{0:X8}' -f ($TestSectorAddress + 8)
    }
    $config | ConvertTo-Json | Set-Content (Join-Path $output 'test_config.json')
    if (-not $EnableFlashTest) { Write-Output 'Flash test DISABLED; no test sector selected.' }
}
Write-Output "Built: $elf"
