param(
    [string]$ProjectRoot = (Join-Path $PSScriptRoot '../../APPA'),
    [string]$OutputDirectory = (Join-Path $PSScriptRoot '../build_appa_diag'),
    [string]$Compiler = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_v9.2/gcc-9.2-arm32-eabi/bin/arm-none-eabi-gcc.exe',
    [string]$Python = 'D:/Python312/python.exe'
)
$ErrorActionPreference = 'Stop'
$project = (Resolve-Path -LiteralPath $ProjectRoot).Path
$output = [IO.Path]::GetFullPath($OutputDirectory)
New-Item -ItemType Directory -Force -Path $output | Out-Null
$compilerDirectory = Split-Path $Compiler -Parent
$newlib = Join-Path (Split-Path $compilerDirectory -Parent) 'arm-none-eabi/newlib'
$flags = @('-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
    '-DCPU_S32K144HFT0VLLT', '-DCPU_S32K144', '-O1', '-g3', '-ffunction-sections',
    '-fdata-sections', '-fshort-enums', '-fno-jump-tables', '-funsigned-char',
    '-fno-common', '-Wall', '-Wextra', "--sysroot=$newlib")
# 与 APPA 的 Debug_FLASH 保持一致。版本目录已有启动文件、OSIF、CAN、LPIT 等，
# 仅 LPI2C 驱动来自新生成的目录，否则同一个函数会被链接两次。
$sourceFolders = @("$project/src", "$project/board", "$project/SDK/S32K144_SDK_4.0.1",
                   "$project/SDK/platform/drivers/src/lpi2c")
$flags += "-I$project/SDK/platform/drivers/inc"
$headers = Get-ChildItem $sourceFolders -Recurse -Filter *.h |
    ForEach-Object DirectoryName | Sort-Object -Unique
foreach ($header in $headers) { $flags += "-I$header" }
$installedSdk = 'D:/S32kDesignStudio/S32DS/software/S32SDK_S32K1XX_RTM_4.0.1'
$flags += "-I$installedSdk/platform/drivers/inc"
$flags += "-I$installedSdk/platform/drivers/src/clock/S32K1xx"
$flags += "-I$installedSdk/platform/devices/S32K144/startup"
$sources = @(Get-ChildItem $sourceFolders -Recurse -Filter *.c)
$sources += Get-Item "$project/Project_Settings/Startup_Code/startup_S32K144.S"
$objects = @()
foreach ($source in $sources) {
    $relative = $source.FullName.Substring($project.Length + 1) -replace '[\\/]', '_'
    $objectFile = Join-Path $output ($relative + '.o')
    & $Compiler @flags -c $source.FullName -o $objectFile
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $($source.FullName)" }
    $objects += $objectFile
}
$elf = Join-Path $output 'APPA.elf'
& $Compiler @flags @objects -nostartfiles --specs=nano.specs --specs=nosys.specs `
    "-T$project/Project_Settings/Linker_Files/S32K144_64_flash.ld" `
    '-Wl,-n,--gc-sections' "-Wl,-Map=$output/APPA.map" -o $elf
if ($LASTEXITCODE -ne 0) { throw 'App A link failed' }
& (Join-Path $compilerDirectory 'arm-none-eabi-size.exe') $elf
if ($LASTEXITCODE -ne 0) { throw 'App A size check failed' }
& $Python "$PSScriptRoot/verify_appa_elf.py" $elf --json "$output/appa_layout.json"
if ($LASTEXITCODE -ne 0) { throw 'App A layout verification failed' }
& (Join-Path $compilerDirectory 'arm-none-eabi-objcopy.exe') -O ihex $elf "$output/APPA.hex"
if ($LASTEXITCODE -ne 0) { throw 'App A HEX export failed' }
& (Join-Path $compilerDirectory 'arm-none-eabi-objcopy.exe') -O binary $elf "$output/APPA.bin"
if ($LASTEXITCODE -ne 0) { throw 'App A BIN export failed' }
Write-Output "Built and checked: $elf (not loaded to board)"
