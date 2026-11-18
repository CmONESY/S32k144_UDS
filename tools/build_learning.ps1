param(
    [string]$Compiler = 'D:/S32kDesignStudio/S32DS/build_tools/gcc_v10.2/gcc-10.2-arm32-eabi/bin/arm-none-eabi-gcc.exe'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$output = Join-Path $root 'build_can'
if (-not (Test-Path -LiteralPath $Compiler)) { throw "Compiler not found: $Compiler" }
New-Item -ItemType Directory -Force -Path $output | Out-Null

# Build the same local source folders used by the IDE, without generated makefiles.
$sources = @(Get-ChildItem "$root/src", "$root/board", "$root/SDK" -Recurse -Filter *.c)
$sources += Get-Item "$root/Project_Settings/Startup_Code/startup_S32K144.S"
$headers = @(Get-ChildItem "$root/src", "$root/board", "$root/SDK" -Recurse -Filter *.h |
    ForEach-Object DirectoryName | Sort-Object -Unique)
$flags = @('-mcpu=cortex-m4', '-mthumb', '-mfpu=fpv4-sp-d16', '-mfloat-abi=hard',
    '-DCPU_S32K144HFT0VLLT', '-DCPU_S32K144', '-O0', '-g3', '-ffunction-sections',
    '-fdata-sections', '-fshort-enums', '-funsigned-char', '-fno-common', '-Wall', '-Wextra')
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
$elf = Join-Path $output 'Test.elf'
& $Compiler @flags @objects -nostartfiles --specs=nano.specs --specs=nosys.specs `
    "-T$root/Project_Settings/Linker_Files/S32K144_64_flash.ld" `
    '-Wl,--gc-sections' "-Wl,-Map=$output/Test.map" -o $elf
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& (Join-Path (Split-Path $Compiler -Parent) 'arm-none-eabi-size.exe') $elf
if ($LASTEXITCODE -ne 0) { throw 'Size check failed' }
Write-Output "Built: $elf"
