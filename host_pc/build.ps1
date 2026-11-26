param([string]$Python = "$PSScriptRoot/.venv/Scripts/python.exe")
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (-not (Test-Path -LiteralPath 'drivers/ControlCAN.dll')) {
        throw 'Missing drivers/ControlCAN.dll; run tools/prepare_driver.py with the vendor archive first.'
    }
    & $Python -m PyInstaller --noconfirm --clean --windowed --onedir `
        --name S32K_UDS_Console --add-binary 'drivers/ControlCAN.dll;drivers' `
        --exclude-module PySide6.QtWebEngineCore --exclude-module PySide6.QtQml `
        --exclude-module PySide6.QtQuick app.py
    if ($LASTEXITCODE -ne 0) { throw 'PyInstaller build failed' }
    Copy-Item -LiteralPath 'README.md' -Destination 'dist/S32K_UDS_Console/使用说明.md'
    Copy-Item -LiteralPath 'drivers/README.md' -Destination 'dist/S32K_UDS_Console/驱动来源.md'
    if (Test-Path -LiteralPath '验证记录.md') {
        Copy-Item -LiteralPath '验证记录.md' -Destination 'dist/S32K_UDS_Console/验证记录.md'
    }
    Write-Output 'Built: dist/S32K_UDS_Console/S32K_UDS_Console.exe'
} finally { Pop-Location }
