param(
    [string]$AppRoot = (Join-Path $PSScriptRoot '../../APPA'),
    [string]$HostCompiler = 'gcc'
)
$ErrorActionPreference = 'Stop'
$root = Split-Path $PSScriptRoot -Parent
$output = Join-Path $root 'outputs/speed_tests'
New-Item -ItemType Directory -Force $output | Out-Null
foreach ($target in @('boot', 'app', 'photo')) {
    $flags = @('-std=c99', '-Wall', '-Wextra', '-Werror',
               "-I$root/tests/speed_fakes", "-I$root/tests/app_diag_fakes")
    $src = "$root/src"
    $display = 'boot_display.c'
    if ($target -eq 'app') {
        $src = "$AppRoot/src"
        $display = 'app_display.c'
        $flags += '-DTEST_APP_A'
    } elseif ($target -eq 'photo') {
        $flags += '-DBOOT_PHOTO_DEMO=1'
    }
    $exe = "$output/$target.exe"
    & $HostCompiler @flags "-I$src" "$root/tests/test_speed_display.c" "$src/speed_adc.c" `
        "$src/oled_text.c" "$src/$display" -o $exe
    if ($LASTEXITCODE) { throw "Compile failed: $target" }
    & $exe "$output/$target.raw"
    if ($LASTEXITCODE) { throw "Test failed: $target" }
}
