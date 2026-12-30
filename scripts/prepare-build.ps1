param([Parameter(Mandatory=$true)][string]$ProjectRoot)
$ErrorActionPreference = 'Stop'
$root = (Resolve-Path -LiteralPath $ProjectRoot).Path
if (!(Test-Path -LiteralPath (Join-Path $root 'CMakeLists.txt')) -or
    !(Test-Path -LiteralPath (Join-Path $root 'src\engine.cpp'))) {
    throw 'Not a Geo Media Converter source directory.'
}
$now = [DateTime]::UtcNow
$safeTime = $now.AddMinutes(-2)
Write-Host ("Windows local time: {0:yyyy-MM-dd HH:mm:ss zzz}" -f [DateTimeOffset]::Now)
Write-Host ("Windows UTC time:   {0:yyyy-MM-dd HH:mm:ss} UTC" -f $now)

# Enumerate the known source layout only. No installed tools, personal
# directories, FFmpeg binaries, or generated build/dist trees are changed.
function Get-PlainFiles([string]$Path) {
    if (!(Test-Path -LiteralPath $Path)) { return }
    $item = Get-Item -LiteralPath $Path -Force
    if (($item.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) {
        Write-Warning "Skipping reparse point: $Path"
        return
    }
    if (!$item.PSIsContainer) { $item; return }
    foreach ($child in (Get-ChildItem -LiteralPath $Path -Force)) {
        if (($child.Attributes -band [IO.FileAttributes]::ReparsePoint) -ne 0) { continue }
        if ($child.PSIsContainer) { Get-PlainFiles $child.FullName }
        else { $child }
    }
}

$files = @(Get-PlainFiles (Join-Path $root 'CMakeLists.txt'))
foreach ($folder in @('src','assets','tests','scripts','installer')) {
    $files += @(Get-PlainFiles (Join-Path $root $folder))
}
$files += @(Get-ChildItem -LiteralPath $root -Filter '*.bat' -File |
    Where-Object { ($_.Attributes -band [IO.FileAttributes]::ReparsePoint) -eq 0 })
$count = 0
foreach ($file in $files) {
    if ($file.LastWriteTimeUtc -gt $now) {
        Write-Host ("Adjusting future timestamp: {0}" -f $file.FullName)
        $file.LastWriteTimeUtc = $safeTime
        $count++
    }
}
Write-Host ("Timestamp preflight: {0} future project file(s) adjusted." -f $count)
Write-Host 'Source contents and Windows system time unchanged.'
