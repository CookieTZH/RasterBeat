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
    $userArgs = @("--user-dir", $UserDir)
    $tempUserDir = -not (Test-Path $UserDir)
}
$packArgs = @()
if ($Pack) { $packArgs = @('--pack', $Pack) }

$shots = @(
    @{ Name = "app-01-library-dark";   Args = @("--page", "library",  "--theme", "dark") + $userArgs },
    @{ Name = "app-02-library-light";  Args = @("--page", "library",  "--theme", "light") + $userArgs },
    @{ Name = "app-03-settings-dark";  Args = @("--page", "settings", "--theme", "dark") + $userArgs + $packArgs },
    @{ Name = "app-04-settings-light"; Args = @("--page", "settings", "--theme", "light") + $userArgs + $packArgs },
    @{ Name = "app-05-about-dark";     Args = @("--page", "about",    "--theme", "dark") + $userArgs },
    @{ Name = "app-06-game-dark";      Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay") + $userArgs },
    @{ Name = "app-07-pause-dark";     Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay", "--overlay", "pause") + $userArgs },
    @{ Name = "app-08-result-dark";    Args = @("--page", "game", "--chart", "Neon Raster", "--overlay", "result") + $userArgs }
)
if ($Pack) {
    $shots += @{ Name = "app-09-game-pack"; Args = @("--page", "game", "--chart", "Neon Raster", "--at", "17.1", "--autoplay") + $userArgs + $packArgs }
}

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
} finally {
    if ($tempUserDir -and (Test-Path $UserDir)) {
        Remove-Item -Recurse -Force $UserDir -ErrorAction SilentlyContinue
    }
}
Write-Host ("done: {0} ok, {1} failed; log: build\screenshot.log" -f $ok, $failed)
if ($failed -gt 0) { exit 1 }
exit 0
