#requires -Version 5.1
<#
.SYNOPSIS
    Capture the RasterBeat verification screenshots headlessly.

.DESCRIPTION
    Runs build/rasterbeat.exe in --screenshot mode for the library, settings,
    about, gameplay, pause and result pages (dark + light themes), waits for
    each process to exit and verifies that the PNG was written. The executable
    auto-selects the Mesa llvmpipe runtime when opengl32.dll sits next to it,
    so no environment variables or launcher are needed.

    Screenshots are written into -OutDir (default: build/screenshots).
    All screenshots use -UserDir (default: build/screenshot_user)
    so the displayed library path stays neutral (no user name / profile path);
    the temporary user directory is removed afterwards. Pass -UserDir "" to use
    the real %APPDATA% profile instead.

.EXAMPLE
    powershell -ExecutionPolicy Bypass -File scripts/capture_screenshots.ps1
    powershell -ExecutionPolicy Bypass -File scripts/capture_screenshots.ps1 -OutDir doc/img/app -Pack relics-of-stars
#>
param(
    [string]$Exe = "",
    [string]$OutDir = "",
    [string]$UserDir = "build\screenshot_user",
    [int]$TimeoutSeconds = 90,
    [string]$Pack = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "build\rasterbeat.exe" }
if (-not $OutDir) { $OutDir = Join-Path $root "build\screenshots" }
if (-not [System.IO.Path]::IsPathRooted($Exe)) { $Exe = Join-Path $root $Exe }
if (-not [System.IO.Path]::IsPathRooted($OutDir)) { $OutDir = Join-Path $root $OutDir }
# The child process runs with $root as its working directory, so resolve the
# relative default user dir against $root for Test-Path / Remove-Item too.
if ($UserDir -and -not [System.IO.Path]::IsPathRooted($UserDir)) { $UserDir = Join-Path $root $UserDir }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null

if (-not (Test-Path $Exe)) {
    Write-Host "ERROR: executable not found: $Exe (run: cmake --build --preset default)"
    exit 2
}

function Run-Shot {
    param([string]$Name, [string[]]$Arguments)
    $png = Join-Path $OutDir ($Name + ".png")
    if (Test-Path $png) { Remove-Item $png -Force }
    $argLine = ($Arguments | ForEach-Object {
        if ($_ -match '\s') { '"' + $_ + '"' } else { $_ }
    }) -join " "
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $Exe
    $psi.Arguments = $argLine
    $psi.WorkingDirectory = $root
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $proc = [System.Diagnostics.Process]::Start($psi)
    if (-not $proc.WaitForExit($TimeoutSeconds * 1000)) {
        try { $proc.Kill() } catch {}
        Write-Host ("[TIMEOUT] {0} after {1}s" -f $Name, $TimeoutSeconds)
        return $false
    }
    $sw.Stop()
    $code = $proc.ExitCode
    if (-not (Test-Path $png)) {
        Write-Host ("[FAIL] {0}: exit={1} ({2:N1}s), PNG missing" -f $Name, $code, $sw.Elapsed.TotalSeconds)
        return $false
    }
    $size = (Get-Item $png).Length
    if ($code -ne 0) {
        Write-Host ("[FAIL] {0}: exit={1} ({2:N1}s), PNG {3:N0} bytes" -f $Name, $code, $sw.Elapsed.TotalSeconds, $size)
        return $false
    }
    Write-Host ("[ok]   {0}.png  {1:N0} bytes  ({2:N1}s)" -f $Name, $size, $sw.Elapsed.TotalSeconds)
    return $true
}

$userArgs = @()
$tempUserDir = $false
if ($UserDir) {
    # The default screenshot user dir is disposable: start from a clean state so
    # records.json / settings.json left by an aborted run cannot leak in.
    if ($UserDir -eq "build\screenshot_user") {
        Remove-Item -Recurse -Force $UserDir -ErrorAction SilentlyContinue
        $tempUserDir = $true
    } else {
        $tempUserDir = -not (Test-Path $UserDir)
    }
    $userArgs = @("--user-dir", $UserDir)
}
$packArgs = @()
if ($Pack) { $packArgs = @('--pack', $Pack) }

# Seed a minimal profile for the community pages: multiplayer enabled so the
# friends page shows the LAN card (skips the low-spec gate), plus one stored
# friend for app-18. This only writes to the disposable screenshot user dir.
if ($UserDir -and $tempUserDir) {
    New-Item -ItemType Directory -Force -Path $UserDir | Out-Null
    $seed = '{"theme":"dark","multiplayer":true,"lowSpecAccepted":false,"club":[["阿星","192.168.1.23"]]}'
    Set-Content -Path (Join-Path $UserDir "settings.json") -Value $seed -Encoding UTF8
}

# New default page (Phigros-style song select): app-10..15. Old Fluent pages
# keep their explicit --page values: app-01..08 + optional app-09 pack shot.
# app-16..18 are the community pages (manager/connect/friends); app-19 is
# produced separately below by --local-duo-test (it writes p1.png/p2.png).
# Each package ships one chart, so the song select shows only the real
# difficulty of each song (no more EZ/HD/IN/AT derivation). app-11/12 use
# original songs (present in any clone) so the --demo-records overlay works for
# both the public 3-song clone and the local 11-entry workspace (community
# songs are local-only). app-15 is the 1920x1080 layout check (11 entries).
$shots = @(
    @{ Name = "app-01-library-dark";   Args = @("--page", "library",  "--theme", "dark") + $userArgs },
    @{ Name = "app-02-library-light";  Args = @("--page", "library",  "--theme", "light") + $userArgs },
    @{ Name = "app-03-settings-dark";  Args = @("--page", "settings", "--theme", "dark") + $userArgs + $packArgs },
    @{ Name = "app-04-settings-light"; Args = @("--page", "settings", "--theme", "light") + $userArgs + $packArgs },
    @{ Name = "app-05-about-dark";     Args = @("--page", "about",    "--theme", "dark") + $userArgs },
    @{ Name = "app-06-game-dark";      Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay") + $userArgs },
    @{ Name = "app-07-pause-dark";     Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay", "--overlay", "pause") + $userArgs },
    @{ Name = "app-08-result-dark";    Args = @("--page", "game", "--chart", "Neon Raster", "--overlay", "result") + $userArgs },
    @{ Name = "app-10-songselect-1440x780"; Args = @("--page", "select", "--width", "1440", "--height", "780") + $userArgs },
    @{ Name = "app-11-songselect-in";  Args = @("--page", "select", "--width", "1440", "--height", "780", "--song", "Glass Current", "--difficulty", "in", "--demo-records") + $userArgs },
    @{ Name = "app-12-songselect-played"; Args = @("--page", "select", "--width", "1440", "--height", "780", "--song", "Neon Raster", "--difficulty", "in", "--demo-records") + $userArgs },
    @{ Name = "app-13-songselect-1280x800"; Args = @("--page", "select", "--width", "1280", "--height", "800") + $userArgs },
    @{ Name = "app-14-songselect-sort-name"; Args = @("--page", "select", "--width", "1440", "--height", "780", "--sort", "name") + $userArgs },
    @{ Name = "app-15-songselect-1920x1080"; Args = @("--page", "select", "--width", "1920", "--height", "1080") + $userArgs },
    @{ Name = "app-16-manager";        Args = @("--page", "manager", "--theme", "dark") + $userArgs },
    @{ Name = "app-17-connect";        Args = @("--page", "connect", "--theme", "dark") + $userArgs },
    @{ Name = "app-18-friends";        Args = @("--page", "friends", "--theme", "dark") + $userArgs }
)
if ($Pack) {
    $shots += @{ Name = "app-09-game-pack"; Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay") + $userArgs + $packArgs }
}
$shots = $shots | Sort-Object { $_.Name }

Write-Host "RasterBeat screenshot capture"
Write-Host "  exe: $Exe"
Write-Host "  out: $OutDir"
$ok = 0
$failed = 0
try {
    foreach ($shot in $shots) {
        $args = @("--log", (Join-Path $root "build\screenshot.log")) + $shot.Args + @("--screenshot", (Join-Path $OutDir ($shot.Name + ".png")))
        if (Run-Shot -Name $shot.Name -Arguments $args) { $ok++ } else { $failed++ }
    }

    # Same-machine duo (app-19): --local-duo-test writes p1.png/p2.png into the
    # user data dir, so run it with a disposable dir and copy the two frames out.
    $duoDir = Join-Path $root "build\screenshot_duo"
    Remove-Item -Recurse -Force $duoDir -ErrorAction SilentlyContinue
    $duoLog = Join-Path $root "build\screenshot_duo.log"
    $duoArgs = @("--local-duo-test", "--song", "Neon Raster", "--user-dir", $duoDir, "--log", $duoLog)
    $duoPsi = New-Object System.Diagnostics.ProcessStartInfo
    $duoPsi.FileName = $Exe
    $duoPsi.Arguments = ($duoArgs | ForEach-Object { if ($_ -match '\s') { '"' + $_ + '"' } else { $_ } }) -join " "
    $duoPsi.WorkingDirectory = $root
    $duoPsi.UseShellExecute = $false
    $duoPsi.CreateNoWindow = $true
    $duoSw = [System.Diagnostics.Stopwatch]::StartNew()
    $duoProc = [System.Diagnostics.Process]::Start($duoPsi)
    $duoDone = $duoProc.WaitForExit($TimeoutSeconds * 1000)
    if (-not $duoDone) { try { $duoProc.Kill() } catch {} }
    $duoSw.Stop()
    $duoPairs = @(
        @{ Src = (Join-Path $duoDir "p1.png"); Dst = "app-19-local-duo-p1.png" },
        @{ Src = (Join-Path $duoDir "p2.png"); Dst = "app-19-local-duo-p2.png" }
    )
    foreach ($pair in $duoPairs) {
        $target = Join-Path $OutDir $pair.Dst
        if (Test-Path $target) { Remove-Item $target -Force }
        if (Test-Path $pair.Src) { Copy-Item $pair.Src $target -Force }
        if ((Test-Path $target) -and ((Get-Item $target).Length -gt 0)) {
            Write-Host ("[ok]   {0}  {1:N0} bytes  ({2:N1}s)" -f $pair.Dst, (Get-Item $target).Length, $duoSw.Elapsed.TotalSeconds)
            $ok++
        } else {
            Write-Host ("[FAIL] {0}: missing (duo exit={1}, log={2})" -f $pair.Dst, $(if ($duoDone) { $duoProc.ExitCode } else { "timeout" }), $duoLog)
            $failed++
        }
    }
    Remove-Item -Recurse -Force $duoDir -ErrorAction SilentlyContinue
} finally {
    if ($tempUserDir -and (Test-Path $UserDir)) {
        Remove-Item -Recurse -Force $UserDir -ErrorAction SilentlyContinue
    }
}
Write-Host ("done: {0} ok, {1} failed; log: build\screenshot.log" -f $ok, $failed)
if ($failed -gt 0) { exit 1 }
exit 0
