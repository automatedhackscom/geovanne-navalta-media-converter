param(
  [Parameter(Mandatory = $true)][string]$Ucrt,
  [Parameter(Mandatory = $true)][string]$Dist
)
$ErrorActionPreference = 'Stop'
$bin = Join-Path $Ucrt 'bin'
$exe = Join-Path $Dist 'GeoMediaConverter.exe'
if (!(Test-Path -LiteralPath $exe)) { throw "Build executable is missing." }
$env:Path = "$bin;$env:Path"

# Prefer Qt's deployment utility, if present. Manually locate platform plugin
# and recurse through imported UCRT DLLs to account for MSYS2's split packages.
$deploy = @('windeployqt6.exe','windeployqt.exe') | ForEach-Object {
    Join-Path $bin $_
} | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
if ($deploy) {
    & $deploy --release --no-translations --dir $Dist $exe
    if ($LASTEXITCODE -ne 0) { Write-Warning "windeployqt returned $LASTEXITCODE; using import scan and plugin fallback." }
}
$platforms = Join-Path $Dist 'platforms'
if (!(Test-Path -LiteralPath (Join-Path $platforms 'qwindows.dll'))) {
    $candidates = @(
      (Join-Path $Ucrt 'share\qt6\plugins\platforms\qwindows.dll'),
      (Join-Path $Ucrt 'lib\qt6\plugins\platforms\qwindows.dll'),
      (Join-Path $Ucrt 'plugins\platforms\qwindows.dll')
    )
    $plugin = $candidates | Where-Object { Test-Path -LiteralPath $_ } | Select-Object -First 1
    if (!$plugin) {
      $plugin = Get-ChildItem -LiteralPath $Ucrt -Filter 'qwindows.dll' -Recurse -File -ErrorAction SilentlyContinue |
        Select-Object -First 1 -ExpandProperty FullName
    }
    if (!$plugin) { throw "Qt platform plugin qwindows.dll not found. Install the UCRT64 qt6-base package." }
    New-Item -ItemType Directory -Force -Path $platforms | Out-Null
    Copy-Item -LiteralPath $plugin -Destination $platforms -Force
}
$scan = Join-Path $bin 'objdump.exe'
if (!(Test-Path -LiteralPath $scan)) { throw "objdump.exe is missing (install GCC/binutils)." }
$visited = New-Object 'System.Collections.Generic.HashSet[string]' ([System.StringComparer]::OrdinalIgnoreCase)
$queue = New-Object 'System.Collections.Generic.Queue[string]'
Get-ChildItem -LiteralPath $Dist -Recurse -File | Where-Object { $_.Extension -in @('.dll','.exe') } | ForEach-Object { $queue.Enqueue($_.FullName) }
while ($queue.Count -gt 0) {
    $file = $queue.Dequeue()
    if (!$visited.Add($file)) { continue }
    # Windows system DLLs remain OS-provided; copy only imported DLLs from UCRT64.
    $info = & $scan -p $file 2>$null
    if ($LASTEXITCODE -ne 0) { throw "Unable to inspect PE imports: $file" }
    foreach ($line in $info) {
        if ($line -match 'DLL Name:\s*(.+?)\s*$') {
            $dll = $Matches[1]
            $local = Join-Path $Dist $dll
            $src = Join-Path $bin $dll
            if (Test-Path -LiteralPath $local) { $queue.Enqueue($local); continue }
            if (Test-Path -LiteralPath $src) {
                Copy-Item -LiteralPath $src -Destination $local -Force
                $queue.Enqueue($local)
            }
        }
    }
}
@"
[Paths]
Prefix=.
Plugins=.
"@ | Set-Content -LiteralPath (Join-Path $Dist 'qt.conf') -Encoding ASCII
foreach ($name in @('Qt6Core.dll','Qt6Gui.dll','Qt6Widgets.dll','platforms\qwindows.dll')) {
    if (!(Test-Path -LiteralPath (Join-Path $Dist $name))) { throw "Missing runtime dependency: $name" }
}
Write-Host "Portable Qt/UCRT64 deployment verified (runtime files present)."
