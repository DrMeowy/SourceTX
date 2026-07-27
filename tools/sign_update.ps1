param(
    [Parameter(Mandatory=$true)][string]$PrivateKey,
    [Parameter(Mandatory=$true)][string]$Firmware,
    [string]$Signature = "$Firmware.sig"
)

$ErrorActionPreference = "Stop"
& openssl dgst -sha256 -sign $PrivateKey -out $Signature $Firmware
if ($LASTEXITCODE -ne 0) { throw "OpenSSL signing failed" }
Write-Host "Created DER ECDSA signature: $Signature"
