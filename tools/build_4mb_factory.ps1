$ErrorActionPreference = 'Stop'

$projectRoot = Split-Path -Parent $PSScriptRoot
$pio = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\platformio.exe'
$python = Join-Path $env:USERPROFILE '.platformio\penv\Scripts\python.exe'

& $pio run -d $projectRoot -e esp32s3_supermini_recovery
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $pio run -d $projectRoot -e esp32s3_supermini_ota
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

& $python (Join-Path $PSScriptRoot 'package_4mb_factory.py')
exit $LASTEXITCODE
