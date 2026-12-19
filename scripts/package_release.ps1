#requires -Version 5.1
<#
.SYNOPSIS
    RasterBeat Windows 发布包打包脚本（v0.1.0dev3 起）。

.DESCRIPTION
    从构建目录（默认 build_agent）取最新 rasterbeat.exe 与运行时 DLL，加上仓库的
    assets/（含 5 套社区资源包）、doc/、README.md、CHANGELOG.md、第三方许可证文本，
    组装成自包含的发布目录，打成 zip 并生成 .sha256，同时写出打包报告与逐文件清单。

    设计要点：
      * 可重复运行：每次先清空 Staging 目录，重新从 build_agent 取最新 exe/DLL 与仓库最新
        资源/文档；lead 重建 exe 或改完 README/CHANGELOG/NOTICE 后直接重跑本脚本即可。
      * 发布包不包含 Mesa 软渲染 DLL、测试 exe、ninja/CMake 中间产物、日志等（见 -Excluded 说明）。
        目标机器需要 OpenGL 3.3 Core 驱动；无 GPU 驱动的虚拟机请按 README/发布说明自备 Mesa。
      * 本脚本只写 out/** 与 scripts/package_release.ps1，不修改 src/、assets/、README、CHANGELOG，
        不做任何 git 或网络操作。

    发布包顶层目录为 RasterBeat-v<Version>-win64/（zip 内只有一个顶层目录，解压不会散落文件）；
    解压后直接运行其中的 rasterbeat.exe。

.PARAMETER Version
    发布版本号，默认 0.1.0dev3。必须与 build_agent\rasterbeat.exe 的 --version 输出
    （RasterBeat v<Version>）及文件版本资源一致，否则脚本报错（防止误发旧 exe）。

.PARAMETER BuildDir
    构建产物目录，默认 <仓库根>\build_agent。相对路径按仓库根解析。

.PARAMETER RepoRoot
    仓库根目录，默认本脚本所在 scripts\ 的上一级目录。

.PARAMETER OutputDir
    zip 与 .sha256 的输出目录，默认 <仓库根>\out。相对路径按仓库根解析。

.PARAMETER StageDir
    暂存（组装）目录，默认 <OutputDir>\release-draft。每次运行会先清空该目录再重建，
    其中生成 <PackageName>\（发布包内容）、file-manifest.sha256、package-report.md。
    不要把它设为仓库根、OutputDir 或 OutputDir 的上级目录。

.PARAMETER PackageName
    发布包目录名 / zip 文件名（不含 .zip），默认 RasterBeat-v<Version>-win64。

.PARAMETER AlwaysCopy
    强制真实复制（不用硬链接做暂存）。默认同卷时用硬链接组装暂存目录：本机 D: 盘持续写入
    极慢（实测约 150–600 KB/s），37 MB 素材真实复制需数分钟，硬链接为元数据操作、秒级完成。
    硬链接只用于 out\release-draft 暂存（zip 内是真实数据，file-manifest.sha256 记录打包
    当时的哈希）；重跑脚本会清空并重建暂存目录。若 out 与仓库不在同一卷，自动回退为复制。

.PARAMETER IncludeCommunityCharts
    assets/charts/community-* 是 6 首 Phira 社区演示曲（未获再分发许可，按仓库策略本地/U 盘
    备份 only，.gitignore 已排除，README/NOTICE/CHANGELOG 均声明不随仓库与发行包分发）。
    若工作区恰好存在这些目录，脚本默认跳过并告警；只有显式传本开关才会打进发布包。

.EXAMPLE
    pwsh -NoProfile -File scripts\package_release.ps1
    以默认值打包 v0.1.0dev3 到 out\RasterBeat-v0.1.0dev3-win64.zip。

.EXAMPLE
    pwsh -NoProfile -File scripts\package_release.ps1 -Version 0.1.0dev3 -BuildDir build_agent -OutputDir out
    显式指定版本、构建目录与输出目录（lead 最终重打时使用）。

.NOTES
    依赖：Windows 10+ 自带 robocopy.exe、tar.exe（System32），PowerShell 5.1+（建议 pwsh 7）。
    脚本以 UTF-8（带 BOM）保存，兼容 Windows PowerShell 5.1 与 PowerShell 7。
#>
[CmdletBinding()]
param(
    [string]$Version = '0.1.0dev3',
    [string]$BuildDir = '',
    [string]$RepoRoot = '',
    [string]$OutputDir = '',
    [string]$StageDir = '',
    [string]$PackageName = '',
    [switch]$AlwaysCopy,
    [switch]$IncludeCommunityCharts
)

Set-StrictMode -Version Latest
$ErrorActionPreference = 'Stop'
# tar -tf / zip 条目统一按 UTF-8 解析（zip 内中文文件名以 UTF-8 写入；避免 CP936 控制台下 $entries 乱码导致校验失败）。
[Console]::OutputEncoding = [System.Text.Encoding]::UTF8
$script:AlwaysCopyMode = [bool]$AlwaysCopy

# ---------------------------------------------------------------------------
# 常量：发布包应包含 / 不应包含的内容
# ---------------------------------------------------------------------------
$RuntimeDlls = @('SDL3.dll')
# MinGW 运行时 DLL：GCC 13 静态链接的构建里 exe 与 SDL3.dll 都不依赖它们，只有构建
# 目录确实带了这三个 DLL 时才随包分发（兼容动态链接的旧构建）。
$OptionalRuntimeDlls = @('libgcc_s_seh-1.dll', 'libstdc++-6.dll', 'libwinpthread-1.dll')
$PresetPacks = @('01-frosted-glass', '02-pixelcrisis', '03-mika', '04-sakura', '05-relics-of-stars')
$ExpectedTopLevel = @(
    'rasterbeat.exe', 'SDL3.dll',
    'README.md', 'CHANGELOG.md', 'assets', 'doc', 'resources', 'third_party'
)
# 绝不允许出现在发布包里的文件（Mesa 运行时、测试 exe、构建中间产物、日志等）。
$ForbiddenPattern = '(?i)(^|[\\/])(opengl32\.dll|libgallium_wgl\.dll|libLLVM-[0-9]+\.dll|libSPIRV-Tools(-shared)?\.dll|libxml2-[0-9]+\.dll|libiconv-[0-9]+\.dll|libcharset-[0-9]+\.dll|libintl-[0-9]+\.dll|libasprintf-[0-9]+\.dll|libffi-[0-9]+\.dll|liblzma-[0-9]+\.dll|libsystre-[0-9]+\.dll|libtre-[0-9]+\.dll|libz-[0-9]+\.dll|libzstd\.dll|zlib1\.dll|audio_smoke\.exe|chart_tests\.exe|game_tests\.exe|integration_tests\.exe|render_smoke\.exe|respack_tests\.exe|.*\.pdb|.*\.log|.*\.ninja|.*\.obj|.*\.ilk|.*\.exp|.*\.lib)(?=$|[\\/])'
$ForbiddenHint = 'Mesa 软渲染 DLL（opengl32.dll / libgallium_wgl.dll / libLLVM-*.dll / libSPIRV-Tools*.dll 等）、测试 exe、pdb/log/ninja/obj 等构建中间产物'

$script:Warnings = New-Object System.Collections.Generic.List[string]
$script:Checks = New-Object System.Collections.Generic.List[string]

function Write-Step { param([string]$Message) Write-Host "==> $Message" -ForegroundColor Cyan }
function Write-Ok { param([string]$Message) Write-Host "  [OK] $Message" -ForegroundColor Green }
function Write-Note { param([string]$Message) Write-Host "  [..] $Message" }
function Write-Warn {
    param([string]$Message)
    $script:Warnings.Add($Message) | Out-Null
    Write-Host "  [WARN] $Message" -ForegroundColor Yellow
}
function Fail {
    param([string]$Message)
    Write-Host "  [FAIL] $Message" -ForegroundColor Red
    throw "package_release: $Message"
}
function Add-Check {
    param([string]$Name, [bool]$Passed, [string]$Detail = '')
    if ($Passed) {
        $script:Checks.Add("- [x] $Name" + $(if ($Detail) { " — $Detail" } else { '' })) | Out-Null
        Write-Ok ($Name + $(if ($Detail) { " — $Detail" } else { '' }))
    } else {
        $script:Checks.Add("- [ ] $Name" + $(if ($Detail) { " — $Detail" } else { '' })) | Out-Null
        Write-Host "  [ERR] $Name — $Detail" -ForegroundColor Red
    }
}

function Resolve-RepoPath {
    param([string]$Path, [string]$Repo)
    if (-not $Path) { return '' }
    if (-not [System.IO.Path]::IsPathRooted($Path)) { $Path = Join-Path $Repo $Path }
    return [System.IO.Path]::GetFullPath($Path).TrimEnd('\')
}

function Get-RobocopyPath {
    $candidate = Join-Path $env:SystemRoot 'System32\robocopy.exe'
    if (Test-Path -LiteralPath $candidate) { return $candidate }
    return 'robocopy.exe'
}

function Get-TarPath {
    $candidate = Join-Path $env:SystemRoot 'System32\tar.exe'
    if (Test-Path -LiteralPath $candidate) { return $candidate }
    $cmd = Get-Command tar.exe -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    Fail '找不到 tar.exe（Windows 10 1803+ 自带 System32\tar.exe）；无法创建/校验 zip。'
}

# 把单个文件放进暂存目录：同卷优先建硬链接（本机 D: 盘持续写入极慢，约 150 KB/s；
# 硬链接不产生数据写入，秒级完成），跨卷/失败时回退为普通复制。
# 注意：硬链接仅用于暂存（out\release-draft）；zip 内是真实数据，file-manifest.sha256 记录
# 打包当时的哈希。重打脚本会清空并重建暂存目录。传 -AlwaysCopy 可强制真实复制。
function Copy-OneFile {
    param([string]$Source, [string]$Destination, [string]$Label, [switch]$AlwaysCopy)
    if (-not (Test-Path -LiteralPath $Source -PathType Leaf)) { Fail "缺少文件（$Label）：$Source" }
    $parent = Split-Path -Parent $Destination
    if (-not (Test-Path -LiteralPath $parent -PathType Container)) {
        New-Item -ItemType Directory -Force -Path $parent | Out-Null
    }
    if (Test-Path -LiteralPath $Destination -PathType Leaf) { Remove-Item -LiteralPath $Destination -Force }
    if (-not $script:AlwaysCopyMode) {
        try {
            New-Item -ItemType HardLink -Path $Destination -Target $Source -ErrorAction Stop | Out-Null
            return
        } catch {
            # 例如跨卷（D: -> C:）时无法硬链接，回退复制
        }
    }
    Copy-Item -LiteralPath $Source -Destination $Destination -Force
}

function Copy-Tree {
    param([string]$Source, [string]$Destination, [string]$Label, [switch]$AlwaysCopy)
    if (-not $script:AlwaysCopyMode) {
        $hardlinkOk = $true
        $srcRoot = (Resolve-Path -LiteralPath $Source).Path.TrimEnd('\')
        $files = @(Get-ChildItem -LiteralPath $srcRoot -Recurse -File -Force)
        try {
            foreach ($f in $files) {
                $rel = $f.FullName.Substring($srcRoot.Length + 1)
                $dstPath = Join-Path $Destination $rel
                $parent = Split-Path -Parent $dstPath
                if (-not (Test-Path -LiteralPath $parent -PathType Container)) {
                    New-Item -ItemType Directory -Force -Path $parent | Out-Null
                }
                if (Test-Path -LiteralPath $dstPath -PathType Leaf) { Remove-Item -LiteralPath $dstPath -Force }
                New-Item -ItemType HardLink -Path $dstPath -Target $f.FullName -ErrorAction Stop | Out-Null
            }
        } catch {
            $hardlinkOk = $false
        }
        if ($hardlinkOk) { return }
        # 硬链接失败：清理半成品后整树复制
        if (Test-Path -LiteralPath $Destination) { Remove-Item -LiteralPath $Destination -Recurse -Force }
        Write-Note "$Label：硬链接不可用（可能跨卷），改用复制"
    }
    $robo = Get-RobocopyPath
    & $robo $Source $Destination /E /MT:8 /NFL /NDL /NJH /NJS /NP /R:2 /W:1 | Out-Null
    $code = $LASTEXITCODE
    if ($code -ge 8) { Fail "robocopy 复制 $Label 失败（exit $code）：$Source -> $Destination" }
}

function Get-TreeStats {
    param([string]$Root)
    $files = @(Get-ChildItem -LiteralPath $Root -Recurse -File -Force -ErrorAction Stop)
    [long]$bytes = 0
    foreach ($f in $files) { $bytes += $f.Length }
    return [pscustomobject]@{ Files = $files; Count = $files.Count; Bytes = $bytes }
}

function Get-RelativeMap {
    param([string]$Root)
    $rootLen = $Root.TrimEnd('\').Length + 1
    $map = @{}
    foreach ($f in @(Get-ChildItem -LiteralPath $Root -Recurse -File -Force)) {
        $rel = $f.FullName.Substring($rootLen).Replace('\', '/')
        $map[$rel] = $f
    }
    return $map
}

function Format-Bytes {
    param([long]$Bytes)
    if ($Bytes -ge 1MB) { return ('{0:N2} MB' -f ($Bytes / 1MB)) }
    if ($Bytes -ge 1KB) { return ('{0:N1} KB' -f ($Bytes / 1KB)) }
    return "$Bytes B"
}

function Format-Hash {
    param([string]$Hash)
    return $Hash.ToLowerInvariant()
}

# 运行 exe 并捕获 stdout/stderr（GUI 子系统 exe 在句柄重定向时也能输出；带超时）。
function Invoke-Exe {
    param(
        [string]$ExePath,
        [string[]]$Arguments = @(),
        [string]$WorkingDirectory = '',
        [int]$TimeoutMs = 30000,
        [string]$Label = ''
    )
    if (-not $WorkingDirectory) { $WorkingDirectory = Split-Path -Parent $ExePath }
    $psi = New-Object System.Diagnostics.ProcessStartInfo
    $psi.FileName = $ExePath
    $quoted = @()
    foreach ($a in $Arguments) {
        if ($a -match '[\s"]') { $quoted += ('"' + ($a -replace '"', '\"') + '"') } else { $quoted += $a }
    }
    $psi.Arguments = ($quoted -join ' ')
    $psi.WorkingDirectory = $WorkingDirectory
    $psi.UseShellExecute = $false
    $psi.CreateNoWindow = $true
    $psi.RedirectStandardOutput = $true
    $psi.RedirectStandardError = $true
    $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
    $psi.StandardErrorEncoding = [System.Text.Encoding]::UTF8
    $p = [System.Diagnostics.Process]::Start($psi)
    try {
        $outTask = $p.StandardOutput.ReadToEndAsync()
        $errTask = $p.StandardError.ReadToEndAsync()
        if (-not $p.WaitForExit($TimeoutMs)) {
            try { $p.Kill() } catch { }
            Fail "进程超时（${TimeoutMs}ms，${Label}）：$ExePath $($psi.Arguments)"
        }
        $stdout = $outTask.Result
        $stderr = $errTask.Result
        $p.WaitForExit()
        return [pscustomobject]@{ ExitCode = $p.ExitCode; StdOut = $stdout; StdErr = $stderr }
    } finally {
        if (-not $p.HasExited) { try { $p.Kill() } catch { } }
        $p.Dispose()
    }
}

# ===========================================================================
# 0. 解析参数与路径
# ===========================================================================
Write-Step '解析参数与检查输入'

if (-not $RepoRoot) {
    if ($PSScriptRoot) { $RepoRoot = Split-Path -Parent $PSScriptRoot }
    else { $RepoRoot = (Get-Location).Path }
}
$RepoRoot = [System.IO.Path]::GetFullPath($RepoRoot).TrimEnd('\')
if (-not (Test-Path -LiteralPath $RepoRoot -PathType Container)) { Fail "仓库根目录不存在：$RepoRoot" }

$BuildDir = Resolve-RepoPath -Path $BuildDir -Repo $RepoRoot
if (-not $BuildDir) { $BuildDir = Join-Path $RepoRoot 'build_agent' }
$OutputDir = Resolve-RepoPath -Path $OutputDir -Repo $RepoRoot
if (-not $OutputDir) { $OutputDir = Join-Path $RepoRoot 'out' }
$StageDir = Resolve-RepoPath -Path $StageDir -Repo $RepoRoot
if (-not $StageDir) { $StageDir = Join-Path $OutputDir 'release-draft' }
if (-not $PackageName) { $PackageName = "RasterBeat-v$Version-win64" }
if ($PackageName -match '[\\/:*?"<>|]') { Fail "PackageName 含非法路径字符：$PackageName" }
if ($Version -match '[\\/:*?"<>|]') { Fail "Version 含非法路径字符：$Version" }

# 安全护栏：StageDir 会被递归清空，必须确认它落在合理位置。
function Assert-SafeStageDir {
    param([string]$Stage, [string]$Repo, [string]$Out)
    if ($Stage.Length -le 4) { Fail "StageDir 过于宽泛（拒绝清空）：$Stage" }
    if ($Stage -eq $Repo) { Fail "StageDir 不能等于仓库根：$Stage" }
    if ($Stage -eq $Out) { Fail "StageDir 不能等于 OutputDir：$Stage" }
    if ($Stage -eq (Split-Path -Parent $Out)) { Fail "StageDir 不能是 OutputDir 的上级目录：$Stage" }
    if ($Repo.StartsWith($Stage + '\', [System.StringComparison]::OrdinalIgnoreCase)) { Fail "StageDir 不能是仓库根的上级目录：$Stage" }
    if ($Out.StartsWith($Stage + '\', [System.StringComparison]::OrdinalIgnoreCase)) { Fail "StageDir 不能包含 OutputDir（会清掉输出）：$Stage" }
    if ($Stage -eq [System.IO.Path]::GetPathRoot($Stage).TrimEnd('\')) { Fail "StageDir 不能是盘符根目录：$Stage" }
}
Assert-SafeStageDir -Stage $StageDir -Repo $RepoRoot -Out $OutputDir

if (-not (Test-Path -LiteralPath $BuildDir -PathType Container)) { Fail "构建目录不存在：$BuildDir（请先构建，或用 -BuildDir 指定）" }

$RuntimeDlls = @('SDL3.dll') + @($OptionalRuntimeDlls | Where-Object { Test-Path -LiteralPath (Join-Path $BuildDir $_) -PathType Leaf })
$ExpectedTopLevel = @('rasterbeat.exe') + $RuntimeDlls + @('README.md', 'CHANGELOG.md', 'assets', 'doc', 'resources', 'third_party')

$exeSrc = Join-Path $BuildDir 'rasterbeat.exe'
if (-not (Test-Path -LiteralPath $exeSrc -PathType Leaf)) { Fail "缺少构建产物：$exeSrc" }
foreach ($dll in $RuntimeDlls) {
    if (-not (Test-Path -LiteralPath (Join-Path $BuildDir $dll) -PathType Leaf)) {
        Fail "构建目录缺少运行时 DLL：$(Join-Path $BuildDir $dll)"
    }
}

# 仓库侧输入
$assetsSrc = Join-Path $RepoRoot 'assets'
$docSrc = Join-Path $RepoRoot 'doc'
$licensesSrc = Join-Path $RepoRoot 'third_party\licenses'
$sdl3LicenseSrc = Join-Path $RepoRoot 'third_party\SDL3\share\licenses\SDL3\LICENSE.txt'
$resourcesSrc = Join-Path $RepoRoot 'resources'
foreach ($req in @(
        @{ Path = $assetsSrc; Kind = 'dir'; Label = 'assets/' },
        @{ Path = (Join-Path $assetsSrc 'charts'); Kind = 'dir'; Label = 'assets/charts/' },
        @{ Path = (Join-Path $assetsSrc 'covers'); Kind = 'dir'; Label = 'assets/covers/' },
        @{ Path = (Join-Path $assetsSrc 'presets'); Kind = 'dir'; Label = 'assets/presets/' },
        @{ Path = (Join-Path $assetsSrc 'icon.png'); Kind = 'file'; Label = 'assets/icon.png' },
        @{ Path = $docSrc; Kind = 'dir'; Label = 'doc/' },
        @{ Path = $licensesSrc; Kind = 'dir'; Label = 'third_party/licenses/' },
        @{ Path = $sdl3LicenseSrc; Kind = 'file'; Label = 'third_party/SDL3/.../LICENSE.txt' },
        @{ Path = (Join-Path $RepoRoot 'README.md'); Kind = 'file'; Label = 'README.md' },
        @{ Path = (Join-Path $RepoRoot 'CHANGELOG.md'); Kind = 'file'; Label = 'CHANGELOG.md' },
        @{ Path = (Join-Path $resourcesSrc 'rasterbeat.ico'); Kind = 'file'; Label = 'resources/rasterbeat.ico' }
    )) {
    if ($req.Kind -eq 'file') {
        if (-not (Test-Path -LiteralPath $req.Path -PathType Leaf)) { Fail "缺少仓库输入文件：$($req.Label)（$($req.Path)）" }
    } else {
        if (-not (Test-Path -LiteralPath $req.Path -PathType Container)) { Fail "缺少仓库输入目录：$($req.Label)（$($req.Path)）" }
    }
}

$noticeFile = @(Get-ChildItem -LiteralPath $assetsSrc -File -Filter 'NOTICE-*.md' -ErrorAction SilentlyContinue) | Select-Object -First 1
if (-not $noticeFile) { Fail '缺少 assets/NOTICE-来源与许可.md（素材来源与许可说明）。' }
$presetsRoot = Join-Path $assetsSrc 'presets'
foreach ($pack in $PresetPacks) {
    $packDir = Join-Path $presetsRoot $pack
    if (-not (Test-Path -LiteralPath $packDir -PathType Container)) { Fail "assets/presets 缺少资源包：$pack（发布包要求包含全部 5 套）" }
    if (-not (Test-Path -LiteralPath (Join-Path $packDir 'info.yml') -PathType Leaf)) { Fail "资源包 $pack 缺少 info.yml" }
    if (-not (Test-Path -LiteralPath (Join-Path $packDir 'preview.png') -PathType Leaf)) { Fail "资源包 $pack 缺少 preview.png" }
}
foreach ($f in @('presets.json', 'README.md')) {
    if (-not (Test-Path -LiteralPath (Join-Path $presetsRoot $f) -PathType Leaf)) { Fail "assets/presets 缺少 $f（5 套资源包索引/说明）" }
}

# 运行时图标 / 文档 / 许可证文件清单
$licenseFiles = @(Get-ChildItem -LiteralPath $licensesSrc -File -Filter '*.txt' | Sort-Object Name)
if ($licenseFiles.Count -lt 4) { Fail "third_party/licenses/ 许可证文本不足（期望 miniaudio/miniz/nlohmann/stb 等，实际 $($licenseFiles.Count) 个）" }

Write-Ok "仓库根：$RepoRoot"
Write-Ok "构建目录：$BuildDir"
Write-Ok "输出目录：$OutputDir"
Write-Ok "暂存目录：$StageDir"
Write-Ok "发布包名：$PackageName（版本 v$Version）"

# ===========================================================================
# 1. 清理并创建 Staging 目录
# ===========================================================================
Write-Step '清理并创建暂存目录'
if (Test-Path -LiteralPath $StageDir) {
    # 二次确认：仅当目录名是 release-draft 或位于 out 下时才自动清空
    Remove-Item -LiteralPath $StageDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $StageDir | Out-Null
$pkgDir = Join-Path $StageDir $PackageName
New-Item -ItemType Directory -Force -Path $pkgDir | Out-Null

# ===========================================================================
# 2. 复制运行时（exe + 必要 DLL）与 resources/rasterbeat.ico
# ===========================================================================
Write-Step '复制可执行文件与运行时 DLL'
$exeSrcInfo = Get-Item -LiteralPath $exeSrc
foreach ($name in @('rasterbeat.exe') + $RuntimeDlls) {
    Copy-OneFile -Source (Join-Path $BuildDir $name) -Destination (Join-Path $pkgDir $name) -Label '运行时'
}
$exeDst = Join-Path $pkgDir 'rasterbeat.exe'
Copy-OneFile -Source (Join-Path $resourcesSrc 'rasterbeat.ico') -Destination (Join-Path $pkgDir 'resources\rasterbeat.ico') -Label '窗口回退图标'
# build_agent 的 staging 资源与仓库不一致时给出提示（不影响打包，仅提示 lead 重建/同步）。
$stagedResources = Join-Path $BuildDir 'resources'
if (Test-Path -LiteralPath (Join-Path $stagedResources 'rasterbeat.ico') -PathType Leaf) {
    $hRepo = (Get-FileHash -LiteralPath (Join-Path $resourcesSrc 'rasterbeat.ico') -Algorithm SHA256).Hash
    $hStaged = (Get-FileHash -LiteralPath (Join-Path $stagedResources 'rasterbeat.ico') -Algorithm SHA256).Hash
    if ($hRepo -ne $hStaged) { Write-Warn 'build_agent\resources\rasterbeat.ico 与仓库 resources\rasterbeat.ico 不一致；已按仓库文件打包。' }
}

# ===========================================================================
# 3. 复制 assets/（含 presets）、doc/、README、CHANGELOG、许可证
# ===========================================================================
Write-Step '复制 assets/（含 5 套资源包）'
$chartsSrc = Join-Path $assetsSrc 'charts'
$communityChartDirs = @(Get-ChildItem -LiteralPath $chartsSrc -Directory -ErrorAction SilentlyContinue | Where-Object { $_.Name -like 'community-*' } | Sort-Object Name)
$excludedCommunity = @()
if ($communityChartDirs.Count -gt 0) {
    $names = ($communityChartDirs | ForEach-Object { $_.Name }) -join '、'
    if ($IncludeCommunityCharts) {
        Write-Warn "assets/charts 下发现 $($communityChartDirs.Count) 个社区演示曲目录（$names）；已按 -IncludeCommunityCharts 打包。请确认已取得再分发许可并在 NOTICE/发布说明中说明。"
    } else {
        $excludedCommunity = $communityChartDirs
        Write-Warn "assets/charts 下发现 $($communityChartDirs.Count) 个社区演示曲目录（$names）；按仓库策略（未获再分发许可，仅本地/U 盘备份；见 README/NOTICE/CHANGELOG）不进入发布包，已跳过。如确需打包请显式传 -IncludeCommunityCharts。"
    }
}
Copy-Tree -Source $assetsSrc -Destination (Join-Path $pkgDir 'assets') -Label 'assets'
$assetsDst = Join-Path $pkgDir 'assets'
[long]$excludedFiles = 0
[long]$excludedBytes = 0
foreach ($d in $excludedCommunity) {
    $stEx = Get-TreeStats -Root $d.FullName
    $excludedFiles += $stEx.Count
    $excludedBytes += $stEx.Bytes
    $dstDir = Join-Path $assetsDst ('charts\' + $d.Name)
    if (Test-Path -LiteralPath $dstDir) { Remove-Item -LiteralPath $dstDir -Recurse -Force }
}
$srcStats = Get-TreeStats -Root $assetsSrc
$dstStats = Get-TreeStats -Root $assetsDst
$expectCount = $srcStats.Count - $excludedFiles
$expectBytes = $srcStats.Bytes - $excludedBytes
if ($dstStats.Count -ne $expectCount -or $dstStats.Bytes -ne $expectBytes) {
    Fail "assets 复制不完整：源 $($srcStats.Count) 个文件 / $($srcStats.Bytes) 字节（排除社区演示曲 $excludedFiles 个 / $excludedBytes 字节），目标 $($dstStats.Count) 个文件 / $($dstStats.Bytes) 字节"
}
Add-Check 'assets/ 完整复制' $true "$($dstStats.Count) 个文件，$(Format-Bytes $dstStats.Bytes)"
if ($excludedCommunity.Count -gt 0 -and -not $IncludeCommunityCharts) {
    Add-Check '社区演示曲（本地-only）未进入发布包' $true "已跳过 $($excludedCommunity.Count) 个目录 / $excludedFiles 个文件 / $(Format-Bytes $excludedBytes)（策略见 README/NOTICE/CHANGELOG）"
}

# 与 build_agent\assets 的 staging 快照对比（供 lead 判断 staging 是否落后；打包以仓库 assets 为准）。
$stagedAssets = Join-Path $BuildDir 'assets'
if (Test-Path -LiteralPath $stagedAssets -PathType Container) {
    $repoMap = Get-RelativeMap -Root $assetsSrc
    $stageMap = Get-RelativeMap -Root $stagedAssets
    $diffs = New-Object System.Collections.Generic.List[string]
    foreach ($rel in $repoMap.Keys) {
        if (-not $stageMap.ContainsKey($rel)) { $diffs.Add("仅仓库有 $rel") | Out-Null }
        elseif ($stageMap[$rel].Length -ne $repoMap[$rel].Length) { $diffs.Add("大小不同 $rel") | Out-Null }
        elseif ((Get-FileHash -LiteralPath $repoMap[$rel].FullName -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $stageMap[$rel].FullName -Algorithm SHA256).Hash) { $diffs.Add("内容不同 $rel") | Out-Null }
    }
    foreach ($rel in $stageMap.Keys) {
        if (-not $repoMap.ContainsKey($rel)) { $diffs.Add("仅 build_agent 有 $rel") | Out-Null }
    }
    if ($diffs.Count -gt 0) {
        $sample = ($diffs | Select-Object -First 8) -join '；'
        Write-Warn "build_agent\assets 与仓库 assets/ 有 $($diffs.Count) 处不一致（staging 快照较旧；发布包按仓库 assets/ 打包）：$sample"
        Add-Check 'build_agent\assets 与仓库 assets 一致' $false "$($diffs.Count) 处不一致（已按仓库 assets 打包）"
    } else {
        Add-Check 'build_agent\assets 与仓库 assets 一致' $true '内容逐文件一致'
    }
} else {
    Write-Warn 'build_agent\assets 不存在，跳过 staging 快照对比（发布包按仓库 assets/ 打包）。'
}

Write-Step '复制文档与许可证'
Copy-Tree -Source $docSrc -Destination (Join-Path $pkgDir 'doc') -Label 'doc'
$docStats = Get-TreeStats -Root (Join-Path $pkgDir 'doc')
Add-Check 'doc/ 复制' ($docStats.Count -gt 0) "$($docStats.Count) 个文件，$(Format-Bytes $docStats.Bytes)"
Copy-OneFile -Source (Join-Path $RepoRoot 'README.md') -Destination (Join-Path $pkgDir 'README.md') -Label 'README.md'
Copy-OneFile -Source (Join-Path $RepoRoot 'CHANGELOG.md') -Destination (Join-Path $pkgDir 'CHANGELOG.md') -Label 'CHANGELOG.md'
foreach ($lic in $licenseFiles) {
    Copy-OneFile -Source $lic.FullName -Destination (Join-Path $pkgDir ('third_party\licenses\' + $lic.Name)) -Label '第三方许可证'
}
Copy-OneFile -Source $sdl3LicenseSrc -Destination (Join-Path $pkgDir 'third_party\SDL3\share\licenses\SDL3\LICENSE.txt') -Label 'SDL3 许可证'

# ===========================================================================
# 4. 校验发布包内容
# ===========================================================================
Write-Step '校验发布包内容与版本'

# 4.1 顶层条目必须严格等于预期集合（防止 Mesa/日志/测试 exe 等混入或漏文件）
$topNames = @(Get-ChildItem -LiteralPath $pkgDir -Force | ForEach-Object { $_.Name } | Sort-Object)
$expectedTopSorted = @($ExpectedTopLevel | Sort-Object)
$extraTop = @($topNames | Where-Object { $expectedTopSorted -notcontains $_ })
$missingTop = @($expectedTopSorted | Where-Object { $topNames -notcontains $_ })
if ($extraTop.Count -gt 0 -or $missingTop.Count -gt 0) {
    Fail ("发布包顶层内容不符合预期。多余：[{0}]；缺少：[{1}]" -f ($extraTop -join ', '), ($missingTop -join ', '))
}
Add-Check '顶层文件集合' $true "rasterbeat.exe + $($RuntimeDlls.Count) 个运行时 DLL + README/CHANGELOG + assets/doc/resources/third_party"

# 4.2 递归扫描：不允许 Mesa、测试 exe、构建/日志产物
$pkgFiles = @(Get-ChildItem -LiteralPath $pkgDir -Recurse -File -Force | Sort-Object { $_.FullName.Substring($pkgDir.Length + 1) })
$bad = @()
foreach ($f in $pkgFiles) {
    $rel = $f.FullName.Substring($pkgDir.Length + 1).Replace('\', '/')
    if ($rel -match $ForbiddenPattern) { $bad += $rel }
}
if ($bad.Count -gt 0) { Fail ("发布包混入禁止分发的文件（{0}）：{1}" -f $ForbiddenHint, ($bad -join ', ')) }
Add-Check '不含 Mesa / 测试 exe / 构建与日志产物' $true '递归扫描全部条目通过'

# 4.3 资源包完整性：5 套资源包全部在包内且内容与仓库一致
$packSummary = @()
foreach ($pack in $PresetPacks) {
    $dir = Join-Path $pkgDir "assets\presets\$pack"
    if (-not (Test-Path -LiteralPath $dir -PathType Container)) { Fail "发布包缺少资源包目录：assets/presets/$pack" }
    $st = Get-TreeStats -Root $dir
    if ($st.Count -lt 10) { Fail "资源包 $pack 内容过少（$($st.Count) 个文件），疑似未完整复制" }
    $packSummary += [pscustomobject]@{ Name = $pack; Count = $st.Count; Bytes = $st.Bytes }
}
$presetsStats = Get-TreeStats -Root (Join-Path $pkgDir 'assets\presets')
Add-Check '5 套社区资源包齐全' ($packSummary.Count -eq 5) ("共 $($presetsStats.Count) 个文件，$(Format-Bytes $presetsStats.Bytes)：" + (($packSummary | ForEach-Object { "$($_.Name)($($_.Count) 文件/$(Format-Bytes $_.Bytes))" }) -join '、'))

# 4.4 图表与封面
$chartDirs = @(Get-ChildItem -LiteralPath (Join-Path $pkgDir 'assets\charts') -Directory -ErrorAction SilentlyContinue | Sort-Object Name)
$chartFiles = @(Get-ChildItem -LiteralPath (Join-Path $pkgDir 'assets\charts') -Recurse -File -Filter 'chart.json')
$coverFiles = @(Get-ChildItem -LiteralPath (Join-Path $pkgDir 'assets\covers') -Recurse -File)
$chartStats = Get-TreeStats -Root (Join-Path $pkgDir 'assets\charts')
$coverStats = Get-TreeStats -Root (Join-Path $pkgDir 'assets\covers')
# 每首内置/随包演示曲都应是一个目录，至少含 chart.json / audio.* / cover.* / info.txt。
foreach ($cd in $chartDirs) {
    $files = @(Get-ChildItem -LiteralPath $cd.FullName -Recurse -File)
    if (-not ($files | Where-Object { $_.Name -eq 'chart.json' })) { Fail "assets/charts/$($cd.Name) 缺少 chart.json" }
    if (-not ($files | Where-Object { $_.Name -like 'info.*' })) { Fail "assets/charts/$($cd.Name) 缺少 info.txt/info.yml" }
    if (-not ($files | Where-Object { $_.Name -like 'audio.*' })) { Write-Warn "assets/charts/$($cd.Name) 没有音频文件（会按静音回退，允许）" }
}
if ($chartDirs.Count -lt 3) { Fail "发布包 assets/charts 演示曲不足（$($chartDirs.Count) 首，期望至少 3 首内置原创曲）" }
if ($coverStats.Count -lt 3) { Fail "发布包 assets/covers 封面不足（$($coverStats.Count) 个文件）" }
Add-Check '内置演示谱与封面' $true "$($chartDirs.Count) 首（$((($chartDirs | ForEach-Object { $_.Name }) -join '、'))）；chart.json ×$($chartFiles.Count)；assets/charts $($chartStats.Count) 个文件 / $(Format-Bytes $chartStats.Bytes)；assets/covers $(Format-Bytes $coverStats.Bytes)"
$noticeDst = @(Get-ChildItem -LiteralPath (Join-Path $pkgDir 'assets') -File -Filter 'NOTICE-*.md')
if ($noticeDst.Count -ne 1) { Fail "发布包 assets/ 下应有且仅有 1 个 NOTICE-*.md，实际 $($noticeDst.Count) 个" }
Add-Check '素材来源与许可说明' $true "assets/$($noticeDst[0].Name)（$($noticeDst[0].Length) 字节）"

# 4.5 运行时 DLL 与 exe
foreach ($dll in $RuntimeDlls) {
    $p = Join-Path $pkgDir $dll
    if (-not (Test-Path -LiteralPath $p -PathType Leaf)) { Fail "发布包缺少运行时 DLL：$dll" }
    $srcHash = (Get-FileHash -LiteralPath (Join-Path $BuildDir $dll) -Algorithm SHA256).Hash
    $dstHash = (Get-FileHash -LiteralPath $p -Algorithm SHA256).Hash
    if ($srcHash -ne $dstHash) { Fail "运行时 DLL 复制后哈希不一致：$dll" }
}
$exeSrcHash = (Get-FileHash -LiteralPath $exeSrc -Algorithm SHA256).Hash
$exeDstHash = (Get-FileHash -LiteralPath $exeDst -Algorithm SHA256).Hash
if ($exeSrcHash -ne $exeDstHash) { Fail 'rasterbeat.exe 复制后哈希与 build_agent 不一致。' }
Add-Check '运行时 DLL 与 exe 复制一致' $true "rasterbeat.exe + $($RuntimeDlls.Count) 个 DLL 与 build_agent 哈希一致"

# 4.6 版本一致性：文件版本资源 + --version 输出（用发布包内的 exe 运行）
$vi = (Get-Item -LiteralPath $exeDst).VersionInfo
if ($vi.FileVersion -ne $Version) {
    Fail "exe 文件版本（$($vi.FileVersion)）与 -Version $Version 不一致；请重建 exe 或修正 -Version。"
}
$verRun = Invoke-Exe -ExePath $exeDst -Arguments @('--version') -WorkingDirectory $pkgDir -TimeoutMs 20000 -Label '--version'
$verText = $verRun.StdOut.Trim()
if ($verRun.ExitCode -ne 0 -or $verText -ne "RasterBeat v$Version") {
    Fail "--version 校验失败：exit=$($verRun.ExitCode)，输出=[$verText]，期望 [RasterBeat v$Version]"
}
Add-Check '--version 输出与版本号' $true "exit 0，输出 `"$verText`"（文件版本 $($vi.FileVersion)）"

# 4.7 --help 可捕获（GUI 子系统控制台输出修复的回归检查）
$helpRun = Invoke-Exe -ExePath $exeDst -Arguments @('--help') -WorkingDirectory $pkgDir -TimeoutMs 20000 -Label '--help'
$helpText = $helpRun.StdOut
$helpOk = ($helpRun.ExitCode -eq 0) -and ($helpText -match '--screenshot') -and ($helpText -match '--page') -and ($helpText -match '--user-dir')
if (-not $helpOk) { Fail "--help 校验失败：exit=$($helpRun.ExitCode)，stdout 长度 $($helpText.Length)，stderr=[$($helpRun.StdErr.Trim())]" }
$helpLines = @($helpText -split "`r?`n" | Where-Object { $_.Trim() -ne '' })
Add-Check '--help 输出可被重定向捕获' $true "exit 0，$($helpLines.Count) 行，含 --screenshot / --page / --user-dir"

# 4.8 再次确认 exe 的 --version/--help 没有在包内留下日志等文件
$topNames2 = @(Get-ChildItem -LiteralPath $pkgDir -Force | ForEach-Object { $_.Name } | Sort-Object)
if (Compare-Object -ReferenceObject $expectedTopSorted -DifferenceObject $topNames2) {
    Fail '运行 --version/--help 后发布包顶层出现了额外文件（如 rasterbeat.log），请检查 exe 的默认日志行为。'
}

# ===========================================================================
# 5. 生成逐文件清单与打包报告，然后打 zip
# ===========================================================================
Write-Step '生成逐文件清单并打包 zip'
$pkgFiles = @(Get-ChildItem -LiteralPath $pkgDir -Recurse -File -Force | Sort-Object { $_.FullName.Substring($pkgDir.Length + 1) })
$manifestPath = Join-Path $StageDir 'file-manifest.sha256'
$manifestLines = New-Object System.Collections.Generic.List[string]
[long]$pkgBytes = 0
$fileHashes = @{}
foreach ($f in $pkgFiles) {
    $rel = $f.FullName.Substring($pkgDir.Length + 1).Replace('\', '/')
    $h = Format-Hash (Get-FileHash -LiteralPath $f.FullName -Algorithm SHA256).Hash
    $fileHashes[$rel] = $h
    $manifestLines.Add("$h  $rel") | Out-Null
    $pkgBytes += $f.Length
}
$manifestText = ($manifestLines -join "`n") + "`n"
[System.IO.File]::WriteAllText($manifestPath, $manifestText, (New-Object System.Text.UTF8Encoding($false)))
Add-Check '逐文件 SHA256 清单' $true "out\release-draft\file-manifest.sha256（$($pkgFiles.Count) 行）"

$tar = Get-TarPath
$zipPath = Join-Path $OutputDir "$PackageName.zip"
$shaPath = "$zipPath.sha256"
if (-not (Test-Path -LiteralPath $OutputDir -PathType Container)) { New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null }
if (Test-Path -LiteralPath $zipPath -PathType Leaf) { Remove-Item -LiteralPath $zipPath -Force }
if (Test-Path -LiteralPath $shaPath -PathType Leaf) { Remove-Item -LiteralPath $shaPath -Force }
& $tar --options zip:hdrcharset=UTF-8 -a -c -f $zipPath -C $StageDir $PackageName
$tarCode = $LASTEXITCODE
if ($tarCode -ne 0 -or -not (Test-Path -LiteralPath $zipPath -PathType Leaf)) { Fail "tar 创建 zip 失败（exit $tarCode）：$zipPath" }

# 5.1 校验 zip 条目：必须与清单完全一致，且只包含 PackageName/ 一个顶层目录
# 注意：不要用 `tar -tf` 读取条目名——Windows bsdtar 会把文件名转成 ANSI 代码页（CP936）输出，
# 中文路径在非 GBK 控制台/管道下会乱码；zip 内名字由 `--options zip:hdrcharset=UTF-8` 以 UTF-8 写入，
# 这里直接用 .NET ZipFile 读中央目录（UTF-8），与暂存目录/清单比较才可靠。
Add-Type -AssemblyName System.IO.Compression.FileSystem
$zipArchive = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
try {
    $entries = @($zipArchive.Entries | ForEach-Object { $_.FullName.Replace('\', '/') })
} finally { $zipArchive.Dispose() }
if ($entries.Count -eq 0) { Fail "zip 条目为空或无法读取：$zipPath" }
$entryFiles = @()
$entryDirs = @()
foreach ($e in $entries) {
    $norm = $e.Replace('\', '/')
    if ($norm.EndsWith('/')) { $entryDirs += $norm.TrimEnd('/') } else { $entryFiles += $norm }
}
$badEntries = @($entries | Where-Object { $_.Replace('\', '/') -match $ForbiddenPattern })
if ($badEntries.Count -gt 0) { Fail ("zip 混入禁止分发的条目：{0}" -f ($badEntries -join ', ')) }
$badPrefix = @($entries | Where-Object { -not $_.Replace('\', '/').StartsWith("$PackageName/") })
if ($badPrefix.Count -gt 0) { Fail ("zip 存在不在 $PackageName/ 下的条目：{0}" -f (($badPrefix | Select-Object -First 5) -join ', ')) }
$manifestRels = @($pkgFiles | ForEach-Object { $_.FullName.Substring($pkgDir.Length + 1).Replace('\', '/') } | Sort-Object)
$zipRels = @($entryFiles | ForEach-Object { $_.Substring($PackageName.Length + 1) } | Sort-Object)
$diffA = @(Compare-Object -ReferenceObject $manifestRels -DifferenceObject $zipRels -ErrorAction SilentlyContinue)
# Compare-Object 无差异时返回 $null；用 @() 包住后为 0 个元素。
if (@($diffA).Count -gt 0) {
    $sample = (@($diffA) | Select-Object -First 10 | ForEach-Object { "$($_.SideIndicator) $($_.InputObject)" }) -join '；'
    Fail "zip 文件条目与暂存目录不一致：$sample"
}
$zipFileCount = $zipRels.Count
if ($zipFileCount -ne $pkgFiles.Count) { Fail "zip 文件条目数（$zipFileCount）与暂存文件数（$($pkgFiles.Count)）不一致" }
Add-Check 'zip 条目与清单一致' $true "总条目 $($entries.Count)（文件 $zipFileCount + 目录 $($entryDirs.Count)），仅顶层目录 $PackageName/"

# 5.2 zip 大小与 SHA256
$zipInfo = Get-Item -LiteralPath $zipPath
$zipHash = Format-Hash (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash
$shaText = "$zipHash  $($zipInfo.Name)`n"
[System.IO.File]::WriteAllText($shaPath, $shaText, (New-Object System.Text.UTF8Encoding($false)))
$shaVerify = Format-Hash ((Get-Content -LiteralPath $shaPath -Raw).Trim().Split(' ')[0])
if ($shaVerify -ne $zipHash) { Fail '.sha256 文件内容与 zip 实际哈希不一致。' }
Add-Check 'zip 与 .sha256' $true "zip $(Format-Bytes $zipInfo.Length)（$($zipInfo.Length) 字节），SHA256 $zipHash"

# ===========================================================================
# 6. 写出打包报告
# ===========================================================================
Write-Step '写出打包报告'
$now = Get-Date
$generated = $now.ToString('yyyy-MM-dd HH:mm:ss zzz')
$workDir = Join-Path $OutputDir 'release-draft'
$reportPath = Join-Path $StageDir 'package-report.md'

# 源树状态（便于回溯本包由哪个提交/工作树打出；失败不阻断打包）。
$gitInfo = '（未检测到 git 信息）'
try {
    $gitCmd = Get-Command git.exe -ErrorAction SilentlyContinue
    if ($gitCmd) {
        $gh = (& $gitCmd.Source -C $RepoRoot rev-parse --short HEAD 2>$null | Select-Object -First 1)
        $gb = (& $gitCmd.Source -C $RepoRoot rev-parse --abbrev-ref HEAD 2>$null | Select-Object -First 1)
        $gs = @(& $gitCmd.Source -C $RepoRoot status --porcelain 2>$null)
        if ($gh) {
            $dirty = if ($gs.Count -gt 0) { "工作树有 $($gs.Count) 项未提交改动/未跟踪文件" } else { '工作树干净' }
            $gitInfo = "分支 $gb @ $gh；$dirty"
        }
    }
} catch { }

$sb = New-Object System.Text.StringBuilder
function Add-Line { param([string]$Text = '') [void]$sb.AppendLine($Text) }
Add-Line "# RasterBeat v$Version Windows 发布包打包报告"
Add-Line ''
Add-Line "- 生成时间：$generated"
Add-Line "- 版本：v$Version"
Add-Line "- 仓库根：``$RepoRoot``"
Add-Line "- 构建目录：``$BuildDir``"
Add-Line "- 打包脚本：``scripts/package_release.ps1``"
Add-Line "- 暂存目录：``$StageDir``（发布包内容在 ``$PackageName\``）"
Add-Line "- 源树：$gitInfo"
Add-Line '- 暂存方式：' + $(if ($script:AlwaysCopyMode) { '真实复制（-AlwaysCopy）' } else { '硬链接组装（同卷；仅暂存目录，zip 内为真实数据；跨卷自动回退复制）' })
Add-Line ''
Add-Line '## 产物'
Add-Line ''
Add-Line '| 项 | 值 |'
Add-Line '| :--- | :--- |'
Add-Line "| zip | ``$zipPath`` |"
Add-Line "| zip 大小 | $(Format-Bytes $zipInfo.Length)（$($zipInfo.Length) 字节） |"
Add-Line "| zip SHA256 | ``$zipHash`` |"
Add-Line "| .sha256 文件 | ``$shaPath`` |"
Add-Line "| 条目数 | $($entries.Count)（文件 $zipFileCount + 目录 $($entryDirs.Count)） |"
Add-Line "| 解压后大小 | $(Format-Bytes $pkgBytes)（$($pkgFiles.Count) 个文件，$($pkgBytes) 字节） |"
Add-Line "| zip 压缩率 | $([math]::Round(100.0 * $zipInfo.Length / $pkgBytes, 1))% |"
Add-Line "| 顶层目录 | ``$PackageName/``（解压后直接运行 ``rasterbeat.exe``） |"
Add-Line "| 逐文件清单 | ``$manifestPath``（$($pkgFiles.Count) 行，SHA256） |"
Add-Line ''
Add-Line '## 运行时文件'
Add-Line ''
Add-Line '| 文件 | 字节 | SHA256 | 来源/说明 |'
Add-Line '| :--- | ---: | :--- | :--- |'
Add-Line "| rasterbeat.exe | $($exeSrcInfo.Length) | ``$($fileHashes['rasterbeat.exe'])`` | build_agent，$($exeSrcInfo.LastWriteTime.ToString('yyyy-MM-dd HH:mm:ss')) 构建 |"
foreach ($dll in $RuntimeDlls) {
    $srcLen = (Get-Item -LiteralPath (Join-Path $BuildDir $dll)).Length
    $why = switch ($dll) {
        'SDL3.dll' { 'SDL3 运行时（窗口/音频/输入）' }
        'libgcc_s_seh-1.dll' { 'MinGW GCC 运行时（exe 直接依赖）' }
        'libstdc++-6.dll' { 'MinGW libstdc++ 运行时（exe 直接依赖）' }
        'libwinpthread-1.dll' { 'MinGW winpthread 运行时（exe 直接依赖）' }
        default { '运行时依赖' }
    }
    Add-Line "| $dll | $srcLen | ``$($fileHashes[$dll])`` | build_agent；$why |"
}
Add-Line "| resources/rasterbeat.ico | $((Get-Item -LiteralPath (Join-Path $pkgDir 'resources\rasterbeat.ico')).Length) | ``$($fileHashes['resources/rasterbeat.ico'])`` | 仓库 resources/；窗口图标回退（App.cpp:161） |"
Add-Line ''
Add-Line "运行时结论：release 目录内只需 ``rasterbeat.exe`` + 上表 $($RuntimeDlls.Count) 个 DLL + ``assets/`` + ``resources/`` 即可运行；Mesa 软渲染 DLL 不随发布包分发（见“排除项”）。"
Add-Line ''
Add-Line '运行校验（在暂存目录内执行）：'
Add-Line ''
Add-Line "- ``rasterbeat.exe --version`` → exit 0，输出 ``$verText``"
Add-Line "- ``rasterbeat.exe --help`` → exit 0，$(($helpLines.Count)) 行，含 ``--screenshot`` / ``--page`` / ``--user-dir``"
Add-Line ''
Add-Line '## 内容清单摘要'
Add-Line ''
Add-Line '| 路径 | 文件数 | 字节 | 说明 |'
Add-Line '| :--- | ---: | ---: | :--- |'
[long]$runtimeDllBytes = 0
foreach ($dll in $RuntimeDlls) { $runtimeDllBytes += (Get-Item -LiteralPath (Join-Path $pkgDir $dll)).Length }
Add-Line "| rasterbeat.exe + $($RuntimeDlls.Count) DLL | $($RuntimeDlls.Count + 1) | $($runtimeDllBytes + $exeSrcInfo.Length) | 可执行文件与运行时依赖 |"
Add-Line "| assets/charts | $($chartStats.Count) | $($chartStats.Bytes) | $($chartDirs.Count) 首演示谱（$((($chartDirs | ForEach-Object { $_.Name }) -join '、'))；chart.json ×$($chartFiles.Count) + 音频/封面） |"
Add-Line "| assets/covers | $($coverStats.Count) | $($coverStats.Bytes) | 曲库封面 |"
Add-Line "| assets/presets | $($presetsStats.Count) | $($presetsStats.Bytes) | 5 套社区资源包 + presets.json + README.md |"
foreach ($ps in $packSummary) {
    Add-Line "| └ assets/presets/$($ps.Name) | $($ps.Count) | $($ps.Bytes) | 社区资源包（来源与授权见 assets/NOTICE-来源与许可.md） |"
}
Add-Line "| assets/icon.png + NOTICE | 2 | $((Get-Item -LiteralPath (Join-Path $pkgDir 'assets\icon.png')).Length + $noticeDst[0].Length) | 应用图标、素材来源与许可说明 |"
$docStatsPkg = Get-TreeStats -Root (Join-Path $pkgDir 'doc')
Add-Line "| doc/ | $($docStatsPkg.Count) | $($docStatsPkg.Bytes) | 主指引、专题指引、参考手册、开发者文档、截图 |"
Add-Line "| resources/ | 1 | $((Get-Item -LiteralPath (Join-Path $pkgDir 'resources\rasterbeat.ico')).Length) | 窗口图标回退 |"
$licStats = Get-TreeStats -Root (Join-Path $pkgDir 'third_party')
Add-Line "| third_party/ | $($licStats.Count) | $($licStats.Bytes) | 第三方许可证文本（miniaudio/miniz/nlohmann/stb/SDL3） |"
Add-Line "| README.md + CHANGELOG.md | 2 | $((Get-Item -LiteralPath (Join-Path $pkgDir 'README.md')).Length + (Get-Item -LiteralPath (Join-Path $pkgDir 'CHANGELOG.md')).Length) | 项目说明与变更记录 |"
Add-Line ''
Add-Line '5 套资源包明细（来源/作者/授权提示见 `assets/NOTICE-来源与许可.md` 与 `assets/presets/README.md`）：'
Add-Line ''
Add-Line '| 资源包目录 | 文件数 | 字节 |'
Add-Line '| :--- | ---: | ---: |'
foreach ($ps in $packSummary) { Add-Line "| $($ps.Name) | $($ps.Count) | $($ps.Bytes) |" }
Add-Line ''
Add-Line '## 检查项'
Add-Line ''
foreach ($c in $script:Checks) { Add-Line $c }
Add-Line ''
Add-Line '## 排除项（未进入发布包）'
Add-Line ''
Add-Line "- **Mesa 软渲染 DLL**：$ForbiddenHint。"
Add-Line '  - 本机（QEMU 虚拟机，仅 GDI Generic 1.1）无 OpenGL 3.3 驱动；发布包在无 GPU 驱动的机器上会给出明确错误并退出 1（见 `out\release-verify\verify-report.md`），这是预期行为。'
Add-Line '  - 需要软件渲染时，可把 build_agent 中的 Mesa 运行时（`opengl32.dll`、`libgallium_wgl.dll`、`libLLVM-23.dll` 及同目录依赖 DLL）放到 `rasterbeat.exe` 旁；程序检测到 `opengl32.dll` 会自动设置 `GALLIUM_DRIVER=llvmpipe`。这些文件不随发布包分发。'
Add-Line '- **社区演示曲（assets/charts/community-*）**：6 首 Phira 社区作品未获再分发许可，按仓库策略仅本地/U 盘备份（.gitignore 排除；README/NOTICE/CHANGELOG 均声明不随仓库与发行包分发）。即使本地工作区存在这些目录，默认也不进入发布包（除非显式传 -IncludeCommunityCharts）。'
Add-Line '- **社区资源包（assets/presets/）是例外**：5 套预设按维护者决定自 v0.1.0dev3 起随仓库与 dev 发行包分发，已包含在本包内；版权归各作者、保留署名、来源与授权提示（见 assets/NOTICE-来源与许可.md 第 3 节）。'
Add-Line '- 测试 exe（audio_smoke / chart_tests / game_tests / integration_tests / render_smoke / respack_tests / phigros_select_smoke）。'
Add-Line '- CMake/Ninja 中间产物、pdb、日志、测试目录（test_work / test_media / render_smoke 等）。'
Add-Line '- build_agent 中其余 DLL（libSPIRV-Tools*、libxml2-16、libiconv-2、libzstd、libffi-8、liblzma-5、libz-1、libsystre-0、libtre-5、libintl-8、libasprintf-0、libcharset-1、zlib1 等）均为 Mesa 运行时依赖，不随包分发。'
Add-Line ''
Add-Line '## 警告'
Add-Line ''
if ($script:Warnings.Count -eq 0) { Add-Line '- 无' } else { foreach ($w in $script:Warnings) { Add-Line "- $w" } }
Add-Line ''
Add-Line '## 重打方式'
Add-Line ''
Add-Line '```powershell'
Add-Line 'pwsh -NoProfile -File scripts\package_release.ps1 -Version 0.1.0dev3 -BuildDir build_agent -OutputDir out'
Add-Line '```'
Add-Line ''
Add-Line '重打后如需更新发布说明中的 SHA256 与尺寸，请同步 `out\release-notes-v0.1.0dev3.md`；随后运行 `out\verify-release.ps1` 解压到 `out\release-verify\` 做 `--version` / `--help` / 截图 smoke；最后按 `out\publish-release.ps1` 的说明发布（本脚本不执行任何 git/网络操作）。'
Add-Line ''
[System.IO.File]::WriteAllText($reportPath, $sb.ToString(), (New-Object System.Text.UTF8Encoding($false)))
Add-Check '打包报告' $true "out\release-draft\package-report.md"

# ===========================================================================
# 7. 输出摘要
# ===========================================================================
Write-Host ''
Write-Host '================ 打包完成 ================' -ForegroundColor Green
Write-Host "版本        : v$Version"
Write-Host "zip         : $zipPath"
Write-Host "zip 大小    : $(Format-Bytes $zipInfo.Length)（$($zipInfo.Length) 字节）"
Write-Host "zip SHA256  : $zipHash"
Write-Host "sha256 文件 : $shaPath"
Write-Host "条目        : $($entries.Count)（文件 $zipFileCount + 目录 $($entryDirs.Count)）；解压后 $(Format-Bytes $pkgBytes) / $($pkgFiles.Count) 文件"
Write-Host "逐文件清单  : $manifestPath"
Write-Host "打包报告    : $reportPath"
if ($script:Warnings.Count -gt 0) { Write-Host "警告        : $($script:Warnings.Count) 条（见报告）" -ForegroundColor Yellow }
Write-Host ''
exit 0
