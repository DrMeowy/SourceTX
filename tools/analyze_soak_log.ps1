param(
    [Parameter(Mandatory = $true)]
    [string]$LogPath
)

$ErrorActionPreference = "Stop"
$resolved = [System.IO.Path]::GetFullPath($LogPath)
if (-not [System.IO.File]::Exists($resolved)) {
    throw "Soak log not found: $resolved"
}

$lines = [System.IO.File]::ReadAllLines($resolved)
$start = 0
for ($index = 0; $index -lt $lines.Count; $index++) {
    if ($lines[$index] -match '\[SOAK\] Guarded HIL started') {
        $start = $index
    }
}

$health = [System.Collections.Generic.List[object]]::new()
$fatal = [System.Collections.Generic.List[string]]::new()
$warnings = [System.Collections.Generic.List[string]]::new()
$pattern = '\[SOAK\] up=(\d+)s screen=(\d+) seen=(\d+)/(\d+) heap=(\d+) min=(\d+) largest=(\d+) psram=(\d+) lvglFree=(\d+) frag=(\d+) obj=(\d+)/(\d+) stack=(\d+) lockMiss=(\d+)'
$performancePattern = 'cpu=(\d+)/(\d+) loop=(\d+)/(\d+)us'
$fatalPattern = 'Guru Meditation|panic.ed|Backtrace:|assert failed|CORRUPT HEAP|heap corruption|brownout|Rebooting|Task watchdog'

for ($index = $start; $index -lt $lines.Count; $index++) {
    $line = $lines[$index]
    if ($line -match $pattern) {
        $uptime = [uint32]$Matches[1]
        $screen = [int]$Matches[2]
        $seen = [int]$Matches[3]
        $screenTotal = [int]$Matches[4]
        $heap = [uint32]$Matches[5]
        $minimumHeap = [uint32]$Matches[6]
        $largestBlock = [uint32]$Matches[7]
        $psram = [uint32]$Matches[8]
        $lvglFree = [uint32]$Matches[9]
        $fragmentation = [int]$Matches[10]
        $objects = [uint32]$Matches[11]
        $objectHighWater = [uint32]$Matches[12]
        $stackHighWater = [uint32]$Matches[13]
        $lockMisses = [uint32]$Matches[14]
        $cpu0 = 0
        $cpu1 = 0
        $averageLoopUs = 0
        $peakLoopUs = 0
        if ($line -match $performancePattern) {
            $cpu0 = [int]$Matches[1]
            $cpu1 = [int]$Matches[2]
            $averageLoopUs = [uint32]$Matches[3]
            $peakLoopUs = [uint32]$Matches[4]
        }
        $health.Add([PSCustomObject]@{
            UptimeSeconds = $uptime
            Screen = $screen
            Seen = $seen
            ScreenTotal = $screenTotal
            Heap = $heap
            MinimumHeap = $minimumHeap
            LargestBlock = $largestBlock
            Psram = $psram
            LvglFree = $lvglFree
            Fragmentation = $fragmentation
            Objects = $objects
            ObjectHighWater = $objectHighWater
            StackHighWater = $stackHighWater
            LockMisses = $lockMisses
            Cpu0 = $cpu0
            Cpu1 = $cpu1
            AverageLoopUs = $averageLoopUs
            PeakLoopUs = $peakLoopUs
        })
    }
    if ($line -match $fatalPattern) { $fatal.Add($line) }
    if ($line -match '\[SOAK\]\[WARN\]') { $warnings.Add($line) }
}

if ($health.Count -eq 0) {
    Write-Output "No SourceTX soak health samples found in $resolved"
    exit 1
}

$first = $health[0]
$last = $health[$health.Count - 1]
$summary = [PSCustomObject]@{
    Log = $resolved
    Samples = $health.Count
    DurationMinutes = [math]::Round(
        ($last.UptimeSeconds - $first.UptimeSeconds) / 60.0, 1)
    ScreensSeen = $last.Seen
    ScreenTotal = $last.ScreenTotal
    HeapStart = $first.Heap
    HeapEnd = $last.Heap
    HeapDelta = [int64]$last.Heap - [int64]$first.Heap
    MinimumHeap = ($health | Measure-Object MinimumHeap -Minimum).Minimum
    MinimumLargestBlock = ($health | Measure-Object LargestBlock -Minimum).Minimum
    MinimumLvglFree = ($health | Measure-Object LvglFree -Minimum).Minimum
    MaximumFragmentation = ($health | Measure-Object Fragmentation -Maximum).Maximum
    MaximumObjects = ($health | Measure-Object ObjectHighWater -Maximum).Maximum
    MinimumStackHighWater = ($health | Measure-Object StackHighWater -Minimum).Minimum
    MaximumLockMisses = ($health | Measure-Object LockMisses -Maximum).Maximum
    MaximumCpu0Percent = ($health | Measure-Object Cpu0 -Maximum).Maximum
    MaximumCpu1Percent = ($health | Measure-Object Cpu1 -Maximum).Maximum
    MaximumAverageLoopUs = ($health | Measure-Object AverageLoopUs -Maximum).Maximum
    MaximumPeakLoopUs = ($health | Measure-Object PeakLoopUs -Maximum).Maximum
    SoakWarnings = $warnings.Count
    FatalEvents = $fatal.Count
}

$summary | Format-List
if ($fatal.Count -gt 0) {
    Write-Output "Fatal runtime lines:"
    $fatal | Select-Object -First 20
    exit 2
}
