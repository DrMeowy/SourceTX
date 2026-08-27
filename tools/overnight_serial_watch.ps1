param(
    [string]$Port = "COM8",
    [int]$Baud = 115200,
    [string]$LogPath = "",
    [int]$ReconnectDelayMs = 1000
)

$ErrorActionPreference = "Stop"
if ([string]::IsNullOrWhiteSpace($LogPath)) {
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $LogPath = Join-Path $PSScriptRoot "..\tmp\sourcetx-soak-$stamp.log"
}
$LogPath = [System.IO.Path]::GetFullPath($LogPath)
$directory = [System.IO.Path]::GetDirectoryName($LogPath)
[System.IO.Directory]::CreateDirectory($directory) | Out-Null

function Write-WatchLine([string]$Text) {
    $line = "{0:O} {1}{2}" -f (Get-Date), $Text, [Environment]::NewLine
    [System.IO.File]::AppendAllText($LogPath, $line)
}

Write-WatchLine "[WATCH] Starting SourceTX serial watcher on $Port at $Baud baud"
while ($true) {
    $serial = $null
    try {
        $serial = [System.IO.Ports.SerialPort]::new(
            $Port,
            $Baud,
            [System.IO.Ports.Parity]::None,
            8,
            [System.IO.Ports.StopBits]::One
        )
        $serial.ReadTimeout = 1000
        $serial.DtrEnable = $false
        $serial.RtsEnable = $false
        $serial.NewLine = "`n"
        $serial.Open()
        Write-WatchLine "[WATCH] Connected"
        while ($serial.IsOpen) {
            try {
                $line = $serial.ReadLine().TrimEnd("`r")
                Write-WatchLine $line
            } catch [System.TimeoutException] {
                # Timeouts expose disconnects without busy-waiting.
            }
        }
    } catch {
        Write-WatchLine "[WATCH] Port unavailable: $($_.Exception.Message)"
    } finally {
        if ($null -ne $serial) {
            if ($serial.IsOpen) { $serial.Close() }
            $serial.Dispose()
        }
    }
    Start-Sleep -Milliseconds $ReconnectDelayMs
}
