#requires -Version 5.1
<#
.SYNOPSIS
    Back up the RasterBeat workspace to a new timestamped folder on the USB drive.

.DESCRIPTION
    Copies the current working tree (including .git, build/, local assets/presets,
    docs and third_party) into D:\RasterBeat\RasterBeat_workspace_<timestamp>.
    Agent scratch folders (build_t*, build_tools, build_assets, test output) are
    excluded. Existing files under D:\RasterBeat are never modified.

    The script verifies file count and total bytes, compares SHA256 of key
    files, runs `rasterbeat.exe --version` from the backup, and writes
    backup-manifest.txt into the backup folder.

.PARAMETER DestinationRoot
    USB root that already contains a RasterBeat folder. Default: D:\RasterBeat.

.PARAMETER SourceRoot
    Workspace root. Default: the repository that contains this script.

.PARAMETER VerifyOnly
    Do not copy. Verify the newest existing backup (or -BackupDir) against the
    current source tree.

.PARAMETER BackupDir
    Explicit backup folder for -VerifyOnly.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File .\scripts\backup-usb.ps1
#>
param(
    [string]$DestinationRoot = 'D:\RasterBeat',
    [string]$SourceRoot = '',
    [switch]$VerifyOnly,
    [string]$BackupDir = ''
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'

function Write-Step([string]$Text) { Write-Host "==> $Text" -ForegroundColor Cyan }
function Write-Ok([string]$Text) { Write-Host "    OK  $Text" -ForegroundColor Green }
function Fail([string]$Text) { Write-Host "FAIL  $Text" -ForegroundColor Red; exit 1 }

if ([string]::IsNullOrWhiteSpace($SourceRoot)) {
    $SourceRoot = Split-Path -Parent (Split-Path -Parent $MyInvocation.MyCommand.Path)
}
$SourceRoot = (Resolve-Path -LiteralPath $SourceRoot).Path
if (-not (Test-Path -LiteralPath (Join-Path $SourceRoot 'CMakeLists.txt'))) {
    Fail "SourceRoot does not look like the RasterBeat workspace: $SourceRoot"
}

$scratchDirs = @(
    'build_t1', 'build_t2', 'build_t3', 'build_t4a', 'build_tools', 'build_assets', 'build_debug',
    'build\render_smoke', 'build\test_work', 'build\test_media', 'build\screenshot_user', 'build\rs_test'
)
$excludeFull = @()
foreach ($d in $scratchDirs) { $excludeFull += (Join-Path $SourceRoot $d) }

function Test-Excluded([string]$FullName) {
    foreach ($ex in $excludeFull) {
        # Only exclude the directory itself and its descendants; a sibling file
        # such as build\render_smoke.exe must still be counted and copied.
        if ($FullName.Equals($ex, [System.StringComparison]::OrdinalIgnoreCase)) { return $true }
        if ($FullName.StartsWith(($ex + '\'), [System.StringComparison]::OrdinalIgnoreCase)) { return $true }
    }
    if ($FullName -match '\\__pycache__(\\|$)') { return $true }
    return $false
}

function Get-TreeStats([string]$Root, [switch]$SkipManifest) {
    $files = Get-ChildItem -LiteralPath $Root -Recurse -File -Force -ErrorAction SilentlyContinue | Where-Object {
        if ($SkipManifest -and $_.Name -eq 'backup-manifest.txt') { return $false }
        return -not (Test-Excluded $_.FullName)
    }
    $count = 0
    [long]$bytes = 0
    foreach ($f in $files) { $count++; $bytes += $f.Length }
    return [pscustomobject]@{ Count = $count; Bytes = $bytes }
}

$keyFiles = @(
    'build\rasterbeat.exe',
    'build\SDL3.dll',
    'build\assets\charts\neon-raster\chart.json',
    'assets\charts\neon-raster\chart.json',
    'assets\presets\presets.json',
    'src\main.cpp',
    'README.md',
    'doc\guide.md',
    'scripts\backup-usb.ps1'
)

function Get-KeyHashes([string]$Root, [switch]$OptionalPresets) {
    $result = [ordered]@{}
    foreach ($rel in $keyFiles) {
        $p = Join-Path $Root $rel
        if (Test-Path -LiteralPath $p) {
            $result[$rel] = (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash
        } elseif ($OptionalPresets -and $rel -like 'assets\presets\*') {
            $result[$rel] = '<absent: local-only community preset>'
        } else {
            Fail "Key file missing under ${Root}: $rel"
        }
    }
    return $result
}

function Test-BackupExecutable([string]$Root) {
    # `--version` only prints when the GUI-subsystem exe is attached to a parent
    # console; run the real screenshot path instead and verify the PNG + log.
    # All verification outputs live under build\_verify and are removed again.
    $exe = Join-Path $Root 'build\rasterbeat.exe'
    if (-not (Test-Path -LiteralPath $exe)) { Fail "Backup executable missing: $exe" }
    $verifyDir = Join-Path $Root 'build\_verify'
    $png = Join-Path $verifyDir 'verify.png'
    $log = Join-Path $verifyDir 'verify.log'
    $userDir = Join-Path $verifyDir 'userdata'
    $shotDir = Join-Path $verifyDir 'shots'
    New-Item -ItemType Directory -Path $shotDir -Force | Out-Null
    try {
        $argLine = '--user-dir "{0}" --page library --theme dark --screenshot "{1}" --log "{2}"' -f $userDir, $png, $log
        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $exe
        $psi.Arguments = $argLine
        $psi.WorkingDirectory = (Join-Path $Root 'build')
        $psi.UseShellExecute = $false
        $psi.CreateNoWindow = $true
        $proc = [System.Diagnostics.Process]::Start($psi)
        if (-not $proc.WaitForExit(45000)) {
            try { $proc.Kill() } catch {}
            Fail 'Backup rasterbeat.exe screenshot check timed out after 45s'
        }
        if ($proc.ExitCode -ne 0) { Fail ("Backup rasterbeat.exe screenshot exited with code " + $proc.ExitCode) }
        if (-not (Test-Path -LiteralPath $png) -or (Get-Item -LiteralPath $png).Length -lt 10000) {
            Fail "Backup screenshot was not produced: $png"
        }
        $logText = ''
        if (Test-Path -LiteralPath $log) { $logText = Get-Content -LiteralPath $log -Raw -ErrorAction SilentlyContinue }
        if ($logText -notmatch '\[screenshot\] OK') { Fail "Backup screenshot log does not contain '[screenshot] OK'" }
        Write-Ok ("backup rasterbeat.exe screenshot OK (PNG {0:N0} bytes)" -f (Get-Item -LiteralPath $png).Length)
    } finally {
        Remove-Item -LiteralPath $verifyDir -Recurse -Force -ErrorAction SilentlyContinue
    }
}

if (-not (Test-Path -LiteralPath $DestinationRoot)) {
    Fail "USB root does not exist: $DestinationRoot (create D:\RasterBeat first; nothing was written)"
}
$DestinationRoot = (Resolve-Path -LiteralPath $DestinationRoot).Path

# ---------------------------------------------------------------------------
# Verify-only mode
# ---------------------------------------------------------------------------
if ($VerifyOnly) {
    if ([string]::IsNullOrWhiteSpace($BackupDir)) {
        $latest = Get-ChildItem -LiteralPath $DestinationRoot -Directory -Filter 'RasterBeat_workspace_*' -ErrorAction SilentlyContinue |
            Sort-Object Name -Descending | Select-Object -First 1
        if (-not $latest) { Fail "No RasterBeat_workspace_* backup found under $DestinationRoot" }
        $BackupDir = $latest.FullName
    }
    if (-not (Test-Path -LiteralPath $BackupDir)) { Fail "Backup directory not found: $BackupDir" }
    $BackupDir = (Resolve-Path -LiteralPath $BackupDir).Path
    Write-Step "Verifying backup: $BackupDir"
    $srcStats = Get-TreeStats $SourceRoot
    $dstStats = Get-TreeStats $BackupDir -SkipManifest
    Write-Host ("    source: {0} files, {1} bytes" -f $srcStats.Count, $srcStats.Bytes)
    Write-Host ("    backup: {0} files, {1} bytes" -f $dstStats.Count, $dstStats.Bytes)
    if ($srcStats.Count -ne $dstStats.Count -or $srcStats.Bytes -ne $dstStats.Bytes) {
        Fail "Source and backup stats differ (source may have changed after the backup; re-run without -VerifyOnly)"
    }
    Write-Ok 'file count and byte count match'
    $srcHashes = Get-KeyHashes $SourceRoot
    $dstHashes = Get-KeyHashes $BackupDir
    foreach ($rel in $srcHashes.Keys) {
        if ($srcHashes[$rel] -ne $dstHashes[$rel]) { Fail "SHA256 mismatch: $rel" }
    }
    Write-Ok ("{0} key files SHA256 match" -f $srcHashes.Count)
    Test-BackupExecutable $BackupDir
    Write-Host ''
    Write-Host "VERIFY OK  $BackupDir" -ForegroundColor Green
    exit 0
}

# ---------------------------------------------------------------------------
# Create a new timestamped backup
# ---------------------------------------------------------------------------
$stamp = Get-Date -Format 'yyyyMMdd_HHmmss'
$backupName = "RasterBeat_workspace_$stamp"
$target = Join-Path $DestinationRoot $backupName
$suffix = 1
while (Test-Path -LiteralPath $target) {
    $backupName = "RasterBeat_workspace_${stamp}_$suffix"
    $target = Join-Path $DestinationRoot $backupName
    $suffix++
}

Write-Step "Backing up workspace"
Write-Host "    source: $SourceRoot"
Write-Host "    target: $target"
New-Item -ItemType Directory -Path $target -Force | Out-Null

$robocopyArgs = @($SourceRoot, $target, '/E', '/COPY:DAT', '/R:1', '/W:1', '/NFL', '/NDL', '/NJH', '/NJS', '/NP')
$xd = @()
foreach ($ex in $excludeFull) { if (Test-Path -LiteralPath $ex) { $xd += $ex } }
if ($xd.Count -gt 0) { $robocopyArgs += '/XD'; $robocopyArgs += $xd }
& robocopy @robocopyArgs | Out-Null
$rc = $LASTEXITCODE
if ($rc -ge 8) { Fail "robocopy failed with exit code $rc" }
Write-Ok ("robocopy completed (exit code {0})" -f $rc)

# Belt and braces: remove any test/scratch leftovers from the copy.
$leftovers = @(
    'build\render_smoke', 'build\test_work', 'build\test_media', 'build\screenshot_user', 'build\rs_test',
    'build_t1', 'build_t2', 'build_t3', 'build_t4a', 'build_tools', 'build_assets', 'build_debug'
)
foreach ($rel in $leftovers) {
    $p = Join-Path $target $rel
    if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Recurse -Force -ErrorAction SilentlyContinue }
}
Get-ChildItem -LiteralPath $target -Recurse -Directory -Force -Filter '__pycache__' -ErrorAction SilentlyContinue |
    ForEach-Object { Remove-Item -LiteralPath $_.FullName -Recurse -Force -ErrorAction SilentlyContinue }

Write-Step 'Comparing source and backup'
$srcStats = Get-TreeStats $SourceRoot
$dstStats = Get-TreeStats $target -SkipManifest
Write-Host ("    source: {0} files, {1} bytes" -f $srcStats.Count, $srcStats.Bytes)
Write-Host ("    backup: {0} files, {1} bytes" -f $dstStats.Count, $dstStats.Bytes)
if ($srcStats.Count -ne $dstStats.Count -or $srcStats.Bytes -ne $dstStats.Bytes) {
    $msg = "File count / byte count mismatch (source={0}/{1}, backup={2}/{3}); backup kept for inspection at $target" -f $srcStats.Count, $srcStats.Bytes, $dstStats.Count, $dstStats.Bytes
    Fail $msg
}
Write-Ok 'file count and byte count match'

Write-Step 'Checking key file hashes'
$srcHashes = Get-KeyHashes $SourceRoot
$dstHashes = Get-KeyHashes $target
foreach ($rel in $srcHashes.Keys) {
    if ($srcHashes[$rel] -ne $dstHashes[$rel]) { Fail "SHA256 mismatch: $rel" }
}
Write-Ok ("{0} key files SHA256 match" -f $srcHashes.Count)

Write-Step 'Running executable from the backup'
Test-BackupExecutable $target

# Manifest (written after stats so it does not affect the count/byte comparison).
$manifest = Join-Path $target 'backup-manifest.txt'
$lines = @()
$lines += 'RasterBeat workspace backup manifest'
$lines += '=================================='
$lines += ("created:        " + (Get-Date -Format 'yyyy-MM-dd HH:mm:ss zzz'))
$lines += ("source:         " + $SourceRoot)
$lines += ("target:         " + $target)
$lines += ("files:          " + $dstStats.Count)
$lines += ("bytes:          " + $dstStats.Bytes)
$lines += ("robocopy exit:  " + $rc)
$lines += 'runtime check:  backup rasterbeat.exe --screenshot OK (PNG + [screenshot] OK log; verify temp removed)'
$lines += ''
$lines += 'Excluded from the backup (agent scratch / disposable test output):'
foreach ($d in $scratchDirs) { $lines += ("  - " + $d) }
$lines += ''
$lines += 'Key file SHA256:'
foreach ($rel in $dstHashes.Keys) { $lines += ("  {0}  {1}" -f $dstHashes[$rel], $rel) }
$lines += ''
$lines += 'Notes:'
$lines += '  - assets/presets/ contains local-only community resource packs; not committed to git.'
$lines += '  - assets/charts/community-*/ contains the 6 local-only Phira community demo charts (see each SOURCE.md); not committed to git; not licensed for redistribution.'
$lines += '  - build/ contains Mesa llvmpipe DLLs for the VM used during development; delete them to use a hardware GL driver.'
$lines += '  - User data (settings, records.json, imported charts, user respacks) lives in %APPDATA%\CookieTZH\RasterBeat and is not part of this backup.'
Set-Content -LiteralPath $manifest -Value $lines -Encoding UTF8

Write-Host ''
Write-Host "BACKUP OK  $target" -ForegroundColor Green
Write-Host ("  files={0}  bytes={1}  manifest={2}" -f $dstStats.Count, $dstStats.Bytes, $manifest)
Write-Host ('  Verify later: powershell -ExecutionPolicy Bypass -File .\scripts\backup-usb.ps1 -VerifyOnly')
exit 0
