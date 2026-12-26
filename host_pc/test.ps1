$ErrorActionPreference = 'Stop'
Push-Location $PSScriptRoot
try {
    New-Item -ItemType Directory -Force artifacts | Out-Null
    if (Get-Command gcc -ErrorAction SilentlyContinue) {
        & gcc -std=c99 -Wall -Wextra -Werror -I../src tests/ecu_bridge.c ../src/uds.c -o artifacts/ecu_bridge.exe
        if ($LASTEXITCODE -ne 0) { throw 'C UDS model build failed' }
        if (Test-Path -LiteralPath '../../APPA/src/uds.c') {
            & gcc -std=c99 -Wall -Wextra -Werror -I../../APPA/src tests/ecu_bridge.c ../../APPA/src/uds.c -o artifacts/appa_bridge.exe
            if ($LASTEXITCODE -ne 0) { throw 'App A UDS model build failed' }
        }
    }
    & ./.venv/Scripts/python.exe -m unittest discover -s tests -v
    if ($LASTEXITCODE -ne 0) { throw 'Protocol tests failed' }
    & ./.venv/Scripts/python.exe app.py --smoke-test artifacts/source_gui
    if ($LASTEXITCODE -ne 0) { throw 'GUI smoke test failed' }
    Write-Output 'Protocol and GUI checks passed. Real CAN is a separate hardware check.'
} finally { Pop-Location }
