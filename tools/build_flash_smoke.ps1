param(
    [string]$Compiler = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_v9.2/gcc-9.2-arm32-eabi/bin/arm-none-eabi-gcc.exe',
    [string]$Python = 'D:/Python312/python.exe'
)
$ErrorActionPreference = 'Stop'
# 仅为当前台架临时预留的0x7E000扇区构建；不会加载或操作开发板。
& "$PSScriptRoot/build_learning.ps1" -Compiler $Compiler -Python $Python `
    -Target RamFlashTest -EnableFlashTest -ConfirmReservedSector -TestSectorAddress 0x7E000
Write-Output 'RAM image only. Manual trigger required.'
Write-Output 'Erase: 0x0007E000..0x0007EFFF; program: 0x0007E000..0x0007E007.'
