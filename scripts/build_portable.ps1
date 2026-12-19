#requires -Version 5.1
<#
.SYNOPSIS
    Build the single-file portable RasterBeat exe (v0.2.0dev1+).

.DESCRIPTION
    Takes the standard release stage (out\release-draft\RasterBeat-v<Version>-win64\,
    built by scripts\package_release.ps1), zips the runtime part into payload.zip,
    embeds it as an RCDATA resource into scripts\portable_launcher\launcher.c and
    links out\RasterBeat-v<Version>-portable.exe.

    The portable exe is completely self-contained: copy it anywhere and run it.
    On first run it extracts the payload to
      %LOCALAPPDATA%\RasterBeat\portable\<version>-<hash>\
    (override: RASTERBEAT_PORTABLE_DIR) and starts rasterbeat.exe with the same
    arguments, returning its exit code. Later runs reuse the extracted copy.

.PARAMETER Version
    Version without the leading "v"; must match the exe --version and the staging dir.
.PARAMETER StageDir
    Release staging dir; default out\release-draft\RasterBeat-v<Version>-win64.
.PARAMETER OutputDir
    Output dir for the portable exe; default out.
.PARAMETER WorkDir
    Scratch dir for payload.zip / .res / generated header; default build_tools\portable.
#>
[CmdletBinding()]
param(
    [string]$Version = '0.2.0dev1',
    [string]$StageDir = '',
    [string]$OutputDir = '',
    [string]$WorkDir = ''
)

$ErrorActionPreference = 'Stop'
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8

$repo = Split-Path -Parent $PSScriptRoot
if (-not $StageDir) { $StageDir = Join-Path $repo "out\release-draft\RasterBeat-v$Version-win64" }
elseif (-not [System.IO.Path]::IsPathRooted($StageDir)) { $StageDir = Join-Path $repo $StageDir }
if (-not $OutputDir) { $OutputDir = Join-Path $repo 'out' }
elseif (-not [System.IO.Path]::IsPathRooted($OutputDir)) { $OutputDir = Join-Path $repo $OutputDir }
if (-not $WorkDir) { $WorkDir = Join-Path $repo 'build_tools\portable' }
elseif (-not [System.IO.Path]::IsPathRooted($WorkDir)) { $WorkDir = Join-Path $repo $WorkDir }

function Fail([string]$Message) { throw "build_portable: $Message" }
function Find-Tool([string]$Name, [string[]]$Candidates) {
    foreach ($c in $Candidates) { if (Test-Path -LiteralPath $c -PathType Leaf) { return $c } }
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    Fail "找不到工具：$Name（可用 -Path 或把 MinGW / Python 加入 PATH）"
}

$python = Find-Tool 'python' @('C:\Users\CookieSalt\AppData\Local\Programs\Python\Python312\python.exe')
$gcc = Find-Tool 'gcc' @('C:\MinGW\bin\gcc.exe')
$windres = Find-Tool 'windres' @('C:\MinGW\bin\windres.exe')
$tar = Join-Path $env:SystemRoot 'System32\tar.exe'

if (-not (Test-Path -LiteralPath (Join-Path $StageDir 'rasterbeat.exe') -PathType Leaf)) {
    Fail "发布暂存目录不存在或缺 rasterbeat.exe：$StageDir（先运行 scripts\package_release.ps1 -Version $Version）"
}
$verOut = & (Join-Path $StageDir 'rasterbeat.exe') --version 2>&1 | Out-String
if ($verOut.Trim() -ne "RasterBeat v$Version") { Fail "暂存目录 exe 版本不符：期望 RasterBeat v$Version，实际 $($verOut.Trim())" }

New-Item -ItemType Directory -Force -Path $WorkDir, $OutputDir | Out-Null
$payloadZip = Join-Path $WorkDir 'payload.zip'
Write-Host "==> 生成内嵌 payload（rasterbeat.exe + SDL3.dll + assets/ + resources/ + licenses）"
& $python (Join-Path $repo 'scripts\portable_launcher\make_payload.py') $StageDir $payloadZip
if ($LASTEXITCODE -ne 0) { Fail "make_payload.py 失败（exit $LASTEXITCODE）" }
$payloadHash = (Get-FileHash -LiteralPath $payloadZip -Algorithm SHA256).Hash.ToLowerInvariant().Substring(0, 8)
$payloadId = "v$Version-$payloadHash"
Write-Host "    payload id: $payloadId"

# Header consumed by launcher.c via __has_include("rb_payload_id.h").
$header = Join-Path $WorkDir 'rb_payload_id.h'
[System.IO.File]::WriteAllText($header, "#define RB_PAYLOAD_ID L`"$payloadId`"`r`n", (New-Object System.Text.UTF8Encoding($false)))

# windres resolves the binary resources relative to -I paths; payload.zip is
# already in WorkDir, stage the icon next to it too.
Copy-Item -LiteralPath (Join-Path $repo 'resources\rasterbeat.ico') -Destination (Join-Path $WorkDir 'rasterbeat.ico') -Force
$res = Join-Path $WorkDir 'launcher.res'
Write-Host "==> windres 嵌入资源"
& $windres -O coff -F pe-x86-64 -I $WorkDir -i (Join-Path $repo 'scripts\portable_launcher\launcher.rc') -o $res
if ($LASTEXITCODE -ne 0) { Fail "windres 失败（exit $LASTEXITCODE）" }

$outName = "RasterBeat-v$Version-portable.exe"
$outExe = Join-Path $OutputDir $outName
Write-Host "==> 编译单文件便携版"
& $gcc -O2 -municode -mwindows -s -I $WorkDir -o $outExe (Join-Path $repo 'scripts\portable_launcher\launcher.c') $res
if ($LASTEXITCODE -ne 0) { Fail "gcc 失败（exit $LASTEXITCODE）" }
if (-not (Test-Path -LiteralPath $outExe -PathType Leaf)) { Fail "未生成 $outExe" }

$hash = (Get-FileHash -LiteralPath $outExe -Algorithm SHA256).Hash.ToLowerInvariant()
$shaFile = "$outExe.sha256"
[System.IO.File]::WriteAllText($shaFile, "$hash  $outName`r`n", (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
Write-Host "================ 便携版完成 ================"
Write-Host "exe      : $outExe"
Write-Host "大小     : $([math]::Round((Get-Item -LiteralPath $outExe).Length / 1MB, 2)) MB"
Write-Host "SHA256   : $hash"
Write-Host "payload  : ${payloadId}（解压到 %LOCALAPPDATA%\RasterBeat\portable\）"
Write-Host "sha256   : $shaFile"
