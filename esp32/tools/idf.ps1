param(
    [ValidateSet('build','menuconfig','flash','monitor','flash-monitor','size','fullclean','set-target')]
    [string]$Action = 'build',
    [string]$Port,
    [string]$IdfPath,
    [string]$ToolsPath = 'C:\Espressif\tools',
    [string]$PythonEnv = 'C:\Espressif\tools\python\v5.5.5\venv'
)
$ErrorActionPreference = 'Stop'
if (-not $IdfPath) {
    if ($env:IDF_PATH -and (Test-Path -LiteralPath "$env:IDF_PATH\tools\idf.py")) {
        $IdfPath = $env:IDF_PATH
    } elseif (Test-Path -LiteralPath 'C:\Espressif\v5.5.5\esp-idf\tools\idf.py') {
        $IdfPath = 'C:\Espressif\v5.5.5\esp-idf'
    } else {
        throw 'ESP-IDF not found. Use an ESP-IDF terminal or provide -IdfPath.'
    }
}
$python = Join-Path $PythonEnv 'Scripts\python.exe'
if (-not (Test-Path -LiteralPath $python)) { throw "Python environment not found: $python" }
$env:IDF_PATH = $IdfPath
$env:IDF_TOOLS_PATH = $ToolsPath
$env:IDF_PYTHON_ENV_PATH = $PythonEnv
$env:IDF_CCACHE_ENABLE = '0'
$romDir = Get-Item -Path (Join-Path $ToolsPath 'esp-rom-elfs\*') -ErrorAction SilentlyContinue |
    Where-Object PSIsContainer | Sort-Object FullName -Descending | Select-Object -First 1
if ($romDir) { $env:ESP_ROM_ELF_DIR = $romDir.FullName }
# 本机 EIM 工具布局。只修改本进程环境，不改系统 PATH 或已安装 SDK。
$toolPatterns = @(
    'xtensa-esp-elf\*\xtensa-esp-elf\bin',
    'esp32ulp-elf\*\esp32ulp-elf\bin',
    'cmake\*\bin',
    'ninja\*'
)
$toolDirs = foreach ($pattern in $toolPatterns) {
    $dir = Get-Item -Path (Join-Path $ToolsPath $pattern) -ErrorAction SilentlyContinue |
        Where-Object PSIsContainer | Sort-Object FullName -Descending | Select-Object -First 1
    if (-not $dir) { throw "Missing tool directory: $pattern" }
    $dir.FullName
}
$env:PATH = (@((Join-Path $PythonEnv 'Scripts')) + @($toolDirs) + @($env:PATH)) -join ';'
Push-Location -LiteralPath (Split-Path -Parent $PSScriptRoot)
try {
    $idfArgs = @()
    if ($Port) { $idfArgs += @('-p', $Port) }
    switch ($Action) {
        'flash-monitor' { $idfArgs += @('flash', 'monitor') }
        'set-target' { $idfArgs += @('set-target', 'esp32') }
        default { $idfArgs += $Action }
    }
    & $python (Join-Path $IdfPath 'tools\idf.py') @idfArgs
    if ($LASTEXITCODE -ne 0) { throw "idf.py failed with exit code $LASTEXITCODE" }
} finally {
    Pop-Location
}
