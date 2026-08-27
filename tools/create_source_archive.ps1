param(
    [string]$Output
)

Set-StrictMode -Version Latest
$ErrorActionPreference = "Stop"

$projectRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if ([string]::IsNullOrWhiteSpace($Output)) {
    $Output = Join-Path (Split-Path $projectRoot -Parent) "SourceTX-source.zip"
}
$Output = [IO.Path]::GetFullPath($Output)

if (Test-Path -LiteralPath $Output) {
    throw "Archive already exists: $Output"
}

$gitDirectory = Join-Path $projectRoot ".git"
if (Test-Path -LiteralPath $gitDirectory -PathType Container) {
    $relativeFiles = @(
        & git -C $projectRoot ls-files --cached --others --exclude-standard
    )
    if ($LASTEXITCODE -ne 0) {
        throw "Unable to enumerate the SourceTX source tree."
    }
}
else {
    $excludedDirectories = @(
        ".git", ".pio", ".vscode", "__pycache__", "diagnostics", "dist",
        "keys", "tmp"
    )
    $excludedExtensions = @(".bin", ".elf", ".key", ".map")
    $relativeFiles = @(
        Get-ChildItem -LiteralPath $projectRoot -File -Recurse | Where-Object {
            $relative = $_.FullName.Substring($projectRoot.Length + 1)
            $parts = $relative -split '[\\/]'
            $excludedDirectories -notcontains $parts[0] -and
                $excludedExtensions -notcontains $_.Extension.ToLowerInvariant() -and
                $_.Name -ne ".env" -and
                ($_.Extension -ne ".pem" -or
                    $relative.Replace('\', '/') -eq "updates/update-public.pem")
        } | ForEach-Object {
            $_.FullName.Substring($projectRoot.Length + 1)
        }
    )
}

Add-Type -AssemblyName System.IO.Compression
$archiveStream = [IO.File]::Open(
    $Output,
    [IO.FileMode]::CreateNew,
    [IO.FileAccess]::ReadWrite,
    [IO.FileShare]::None
)

try {
    $archive = [IO.Compression.ZipArchive]::new(
        $archiveStream,
        [IO.Compression.ZipArchiveMode]::Create,
        $false
    )
    try {
        foreach ($relative in ($relativeFiles | Sort-Object -Unique)) {
            $sourcePath = Join-Path $projectRoot $relative
            if (-not (Test-Path -LiteralPath $sourcePath -PathType Leaf)) {
                continue
            }

            $entryName = "SourceTX/" + $relative.Replace('\', '/')
            $entry = $archive.CreateEntry(
                $entryName,
                [IO.Compression.CompressionLevel]::Optimal
            )
            $entry.LastWriteTime = (Get-Item -LiteralPath $sourcePath).LastWriteTime

            $sourceStream = [IO.File]::OpenRead($sourcePath)
            $entryStream = $entry.Open()
            try {
                $sourceStream.CopyTo($entryStream)
            }
            finally {
                $entryStream.Dispose()
                $sourceStream.Dispose()
            }
        }
    }
    finally {
        $archive.Dispose()
    }
}
finally {
    $archiveStream.Dispose()
}

$archiveInfo = Get-Item -LiteralPath $Output
Write-Output "Source archive created: $($archiveInfo.FullName)"
Write-Output "Archive size: $($archiveInfo.Length) bytes"
