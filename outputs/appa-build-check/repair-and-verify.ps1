$ErrorActionPreference = 'Stop'
$appaRoot = 'C:\Users\Administrator\workspaceS32DS.3.5\APPA'
$checkRoot = 'C:\Users\Administrator\workspaceS32DS.3.5\Test\outputs\appa-build-check'
$sdkRoot = 'D:\S32kDesignStudio\S32DS\software\S32SDK_S32K1XX_RTM_4.0.1'
$localSdk = Join-Path $appaRoot 'SDK\S32K144_SDK_4.0.1'
$compiler = 'D:\S32kDesignStudio\S32DS\build_tools\gcc_b1620\gcc-6.3-arm32-eabi\bin\arm-none-eabi-gcc.exe'

# 补齐同版本 SDK 驱动，不修改 IDE 自动生成的 makefile。
foreach ($relative in @('platform\drivers\src\lpit\lpit_driver.c', 'platform\drivers\src\lpit\lpit_hw_access.h', 'platform\drivers\inc\lpit_driver.h')) {
    $source = Join-Path $sdkRoot $relative
    $destination = Join-Path $localSdk $relative
    if (-not (Test-Path -LiteralPath $destination)) {
        New-Item -ItemType Directory -Path (Split-Path $destination -Parent) -Force | Out-Null
        Copy-Item -LiteralPath $source -Destination $destination
    } elseif ((Get-FileHash -LiteralPath $source).Hash -ne (Get-FileHash -LiteralPath $destination).Hash) {
        throw "Existing SDK file differs: $destination"
    }
}
$mainPath = Join-Path $appaRoot 'src\main.c'
$mainText = [System.IO.File]::ReadAllText($mainPath)
$oldCall = 'PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0, &g_pin_mux_InitConfigArr0);'
$newCall = 'PINS_DRV_Init(NUM_OF_CONFIGURED_PINS0, g_pin_mux_InitConfigArr0);'
if ($mainText.Contains($oldCall)) {
    $backup = Join-Path $checkRoot 'main.before.c'
    if (-not (Test-Path -LiteralPath $backup)) { Copy-Item -LiteralPath $mainPath -Destination $backup }
    [System.IO.File]::WriteAllText($mainPath, $mainText.Replace($oldCall, $newCall), [System.Text.UTF8Encoding]::new($false))
} elseif (-not $mainText.Contains($newCall)) { throw 'GPIO call changed; review before editing.' }

# 沿用 IDE 参数，全量重编译，产物只写工作区的检查目录。
$sources = @(Get-ChildItem (Join-Path $appaRoot 'src'), (Join-Path $appaRoot 'board'), $localSdk -Recurse -Filter '*.c')
$sources += Get-Item (Join-Path $appaRoot 'Project_Settings\Startup_Code\startup_S32K144.S')
$objectRoot = Join-Path $checkRoot 'objects'
New-Item -ItemType Directory -Path $objectRoot -Force | Out-Null
$objects = @()
foreach ($sourceFile in $sources) {
    $relative = $sourceFile.FullName.Substring($appaRoot.Length + 1)
    $object = Join-Path $objectRoot (($relative -replace '[\\/]', '_') + '.o')
    $argumentFile = if ($sourceFile.Extension -eq '.S') {
        Join-Path $appaRoot 'Debug_FLASH\Project_Settings\Startup_Code\startup_S32K144.args'
    } else { Join-Path $appaRoot 'Debug_FLASH\src\main.args' }
    & $compiler ('@' + $argumentFile) -o $object $sourceFile.FullName
    if ($LASTEXITCODE -ne 0) { throw "Compile failed: $relative" }
    $objects += $object
}
$linkArgs = Get-Content (Join-Path $appaRoot 'Debug_FLASH\APPA.args') | Where-Object {
    -not $_.Trim().StartsWith('"./') -and -not $_.StartsWith('-Wl,-Map,')
}
$linkArgsPath = Join-Path $checkRoot 'link.args'
[System.IO.File]::WriteAllLines($linkArgsPath, [string[]]$linkArgs, [System.Text.UTF8Encoding]::new($false))
$elfPath = Join-Path $checkRoot 'APPA.elf'
$mapPath = (Join-Path $checkRoot 'APPA.map').Replace('\', '/')
& $compiler ('@' + $linkArgsPath) @objects ('-Wl,-Map=' + $mapPath) -o $elfPath
if ($LASTEXITCODE -ne 0) { throw 'Link failed' }
& (Join-Path (Split-Path $compiler -Parent) 'arm-none-eabi-size.exe') $elfPath
if ($LASTEXITCODE -ne 0) { throw 'Size check failed' }
Write-Output "Verified full rebuild: $($objects.Count) sources -> $elfPath"
Write-Output 'No board connection or programming performed. Linker layout remains unchanged.'
