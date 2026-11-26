param([switch]$Simulate)
$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    if (-not (Test-Path -LiteralPath '.venv/Scripts/python.exe')) {
        throw 'Create .venv and install requirements.txt first; see README.md.'
    }
    if ($Simulate) { & ./.venv/Scripts/python.exe app.py --simulate }
    else { & ./.venv/Scripts/python.exe app.py }
} finally { Pop-Location }
