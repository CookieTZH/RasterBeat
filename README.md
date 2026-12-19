<!-- 根目录 README；图标位于 doc/img/icon.png -->

<div align="center">
  <p align="center">
    <img align="center" src="doc/img/icon.png" alt="RasterBeat 图标" width="200">
  </p>
  <h1 align="center">RasterBeat</h1>
  <p align="center">面向节奏游戏创作者的玩法引擎 · 当前里程碑：Phigros 读谱与游玩</p>
  <p align="center">A rhythm gameplay engine for creators · current milestone: Phigros chart reader &amp; playable app</p>
</div>

> [!CAUTION]
>
> 适用版本 v0.2.0dev1 ｜ 更新 2026-12-19 ｜ 状态 快照（开发中版本）
>
> 当前可运行构建聚焦“Phigros 风格选歌 + 读谱 + 游玩 + Fluent 3 页面 + 社区谱面/资源包 + 在线搜谱 / 本地 RKS / 好友与同机双打·局域网联机”；节点式玩法编辑器、Lua 扩展、谱面编辑器与打包仍在规划中，命令以当前构建为准。

本页说明 RasterBeat 当前构建的定位、能力与起步方式；字段、格式与模块说明从[文档地图](doc/README.md)进入。

## 了解 RasterBeat

RasterBeat 的长期目标是面向节奏游戏创作者的玩法引擎：用节点与连线组织玩法逻辑，把谱面、音频与判定线放在同一时间轴上编辑，并打包成可运行作品。

当前 **v0.2.0dev1** 是第一步里程碑的社区与联机扩展版：一个 Windows 原生、可游玩的 Phigros 读谱器。它用 **音频时钟作为唯一主时钟**、以确定性判定运行谱面，保留 Phigros 的玩法区域（暂停、连击、分数、进度条、判定线与音符）；启动默认进入 **Phigros 风格选歌界面**（斜切平行四边形、模糊曲绘背景、按每曲真实难度联动、15 秒预览与成绩记录），其余页面采用 Fluent 3 与 Windows 11 官方动效；能够导入官方格式与社区 RPE/PEZ 谱面，支持可选的社区资源包皮肤，并新增 **Manager 在线搜谱、连接 · 本地 RKS、好友与社团（局域网联机 + 同机双打）**。

演示曲目：公开仓库保留 3 首原创演示曲；本地工作区与 U 盘备份另含 6 首 **Phira 社区演示曲**（《人是猫》等，未获再分发许可，不进入公开仓库）与 2 张官方 Phigros《Chronologika（天文钟）》验证谱（IN Lv.13 / HD Lv.9，2026-12-18 加入，本地验证用、不进入公开仓库），因此本地选歌页默认显示 11 个条目（6 首 Phira 社区曲 + Chronologika IN/HD + 3 首原创）；公开克隆只显示 3 首原创与用户导入曲。详见[选歌界面指引](doc/guides/song-select-guide.md)与[素材来源与许可](assets/NOTICE-来源与许可.md)。

## 查看当前能力

#### 🎵 Phigros 风格选歌

- **默认启动页：** 全屏无侧栏；`skewX(-15°)` 平行四边形容器、内容正放；全屏模糊曲绘背景 + 0.3s 交叉过渡；左侧可滚动曲目列表、右侧大曲绘、真实难度线性图标 + 选中光束、曲绘署名、圆形小头像、底部详情条与开始按钮。
- **真实难度联动：** 每首曲只展示它真实拥有的难度（来自 `info.yml` 的 `level` + `difficulty` 定数、谱面 `META.level`、`info.txt` 的 `Level` + `Ranking`，或谱面自身难度；本地 11 个条目中有 8 个 IN、2 个 AT、1 个 HD；《Chronologika》IN 和 HD 各占一个条目），缺失难度的图标、数字与热区留空；切歌自动显示新条目的实际难度，不为缺失难度生成谱面。支持默认 / 难度 / 名称排序、玩家条折叠、滚轮滚动和 2s 开始转场。
- **预览与成绩：** 选曲自动播放 15 秒循环预览（1s 淡入淡出，跟随音乐音量）；成绩按曲目+难度写入 `records.json`，未游玩显示 `0000000` / `00.00%` / `NEW`；自动演示不写成绩。
- **返回流：** 返回箭头回 Fluent 谱面库，设置进 Fluent 设置页；从选歌页开始游玩后，暂停/结算返回“返回选歌”并保留选中曲目/难度与本次成绩。

#### 🎯 读谱与游玩

- **曲库与导入：** 公开仓库内置 3 首原创演示曲；本地/备份另含 6 首 Phira 社区演示曲与 2 张官方《Chronologika》验证谱（`assets/charts/community-*`，8 个目录，本地-only）；支持导入 `.pez` / `.zip` 与谱面文件夹，自动合并 `info.txt` / `info.yml` 元数据，导入失败不污染曲库。**Fluent 谱面库只负责浏览、管理与导入**，不提供“开始游玩”按钮；导入成功后只弹出 Toast 并在谱面库高亮定位新卡片，不跳转页面、不自动开始游玩；游玩统一从选歌页的 **开始**（或 `Enter`）进入。
- **游玩：** 键盘 `D` `F` `J` `K` `Space` 与鼠标/触摸；Tap、Drag、Hold、Flick 四类音符；连击、7 位分数、准确率与 AP / FC / CLEAR 结算。
- **自动演示：** 设置中开启后全自动 Perfect，仍走完整判定与结算，适合读谱与展示。
- **暂停与重开：** `Esc` 或左上按钮暂停，音频时钟冻结；可继续、重新开始或返回曲库。

#### 🎛 界面与动效

- **Fluent 3 界面：** 深色 / 浅色主题、圆角层级、阴影与模糊封面背景；谱面库、设置、关于与游玩四个 Fluent 页面（与选歌页两套视觉可切换，详见[选歌界面指引](doc/guides/song-select-guide.md)）。
- **Windows 11 动效：** 使用 Direct Entrance、Existing Elements、Gentle Exit、Fade 与 Strong Entrance 曲线与 250 / 167 / 83 ms 时长；支持“减少动效”。
- **社区资源包：** 设置页可切换资源包（含随仓库/发行包分发的 5 套社区预设）；替换 Tap / Drag / Flick 贴图与 Perfect / Good 命中特效，缺失时回退内置绘制；Hold 与打击音暂保持内置。

#### 🌐 社区与联机

- **Manager · 搜谱：** 侧栏 **Manager · 搜谱** 提供 **Phira** / **Phigros** 两个谱面来源；输入曲名或关键词搜索，结果可 **详情**（系统浏览器打开来源页）或 **获取并导入**（下载 `.pez` 到用户目录 `downloads/` 后导入曲库），成功后一键 **定位到选歌页**。本地曲库列表支持“搜相关谱面”；搜索/下载/导入失败给出可读提示，不覆盖已有谱面。PEC 文本谱面不收录；搜索与下载在后台线程执行，不阻塞页面绘制。
- **连接 · 本地 RKS：** 本地估算 = 起始值 + 27 个常规槽位 + 3 个完美槽位；手打成绩达到 70% 准确率才参与估算，只计入超过起始值的部分，自动演示不计；保存在 `%APPDATA%\CookieTZH\RasterBeat\local-rks.json`。**TapTap 连接**（可选，二维码）只用于身份确认，不上传成绩、不保存授权凭证、不同步云端 RKS，也不读取或改写 TapTap 游戏存档；未配置 Client ID 时显示“TapTap 未连接 · RKS 为本地估算”。
- **好友与社团：** 好友备注 + 局域网 IPv4 保存在 `settings.json` 的 `club` 字段，支持一键填入房主地址、移除；当前谱面卡片可 **更换曲目** 或 **单人游玩**。
- **局域网联机：** 房主 **创建房间** / 客机 **加入房间**（双方需同曲同音频）；六位房间码，仅接受私有 IPv4 地址；倒计时后开战，实时同步分数、连击与进度并进入结算；断线、暂停或切出窗口会退出对战，单人游玩不中断。局域网换机实测未做，见“已知边界”。
- **同机双打（双窗口）：** **同机双打 · 打开第二窗口** 后，P1 使用 `A` `S` `D` `F`，P2 使用 `J` `K` `L` `;`；3 秒倒计时、共享音频主时钟、各自 HUD 与实时对手分数/连击、暂停/重试/退出与结算；`--local-duo-test` 可自动跑通整局。
- **低于建议配置的门槛：** 以 8 GB 内存 / 4 线程为建议配置；低配时多人对战默认关闭，需在 **设置 → 游玩** 勾选 **已了解后果** 后才能开启 **多人对战**，否则提示“请先确认「已了解后果」”；取消“已了解后果”会同步关闭多人对战。好友页在关闭时显示说明与“前往设置”。

#### ⚙️ 运行基础

- **音频主时钟：** 歌曲时间由 SDL3 音频回调实际消费的 PCM 帧推导；暂停冻结、恢复续播、静音回退，判定不读取墙上时钟。
- **确定性判定：** 判定窗口 ±80 / ±160 / ±180 ms，按时间优先的自动事件队列与固定匹配顺序；同一输入序列在不同帧率/推进分块下结果一致。
- **依赖随仓库提供：** SDL3、miniaudio、nlohmann/json、miniz 与 stb 位于 `third_party/`，构建无需联网。

## 浏览界面截图

启动默认进入 **Phigros 风格选歌页**。下图来自本地 11 条目的演示环境，包含 6 首 Phira 社区曲、两张《Chronologika》验证谱及 3 首原创曲；公开克隆只包含 3 首原创曲。

<p align="center">
  <img src="./doc/img/app/app-10-songselect-1440x780.png" alt="Phigros 风格选歌页 1440×780：选中《人是猫》，仅显示 IN 12，底部显示 0000000、00.00% 与 NEW，右下为开始按钮" width="92%">
</p>

<p align="center">
  <img src="./doc/img/app/app-11-songselect-in.png" alt="已游玩状态：选中 Glass Current、IN 难度（红色选中格），底部显示 0987654 与 98.76%，列表所有行的难度数字同步为 IN 定数" width="92%">
</p>

已游玩示例由 `--demo-records` 内存种子提供（不写盘、不覆盖真实成绩）；真实手玩结果按曲目+难度写入 `%APPDATA%\CookieTZH\RasterBeat\records.json`。更多选歌截图：[1280×800](doc/img/app/app-13-songselect-1280x800.png) · [名称排序](doc/img/app/app-14-songselect-sort-name.png) · [1920×1080](doc/img/app/app-15-songselect-1920x1080.png)。操作与数据说明见[选歌界面指引](doc/guides/song-select-guide.md)。

Fluent 3 页面继续承载谱面库、设置、关于与游玩；从选歌页返回箭头或侧栏“选歌”在两套界面间切换：

<p align="center">
  <img src="./doc/img/app/app-01-library-dark.png" alt="Fluent 3 谱面库（本地 9 首：社区 6 首 + 原创 3 首）：左侧导航含选歌/谱面库/设置/关于，中间卡片网格，右侧选中谱面详情与前往选歌页的提示" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-06-game-dark.png" alt="游玩界面：模糊封面背景、两条动态判定线、音符与命中特效，顶部显示连击与分数，左上为暂停与自动演示标识" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-08-result-dark.png" alt="结算界面：ALL PERFECT、分数 1000000、准确率 100.00%、最大连击 150 与四类判定计数" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-09-game-pack.png" alt="选用星遗物资源包后的同一谱面：Tap、Drag、Flick 与 Perfect/Good 命中特效替换为资源包贴图与序列帧，HUD 与判定不变" width="70%">
</p>

上图为选用本地社区资源包 **星遗物 · Relics of Stars** 后的游玩画面：资源包替换 Tap / Drag / Flick 贴图与命中特效，Hold 仍为内置长条。更多截图： [设置页与资源包选择](doc/img/app/app-03-settings-dark.png) · [关于页](doc/img/app/app-05-about-dark.png) · [暂停遮罩](doc/img/app/app-07-pause-dark.png) · [浅色谱面库](doc/img/app/app-02-library-light.png) · [浅色设置页](doc/img/app/app-04-settings-light.png)。完整操作步骤见[主指引](doc/guide.md)。

v0.2.0dev1 新增的社区与联机页面：

<p align="center">
  <img src="./doc/img/app/app-16-manager.png" alt="Manager · 搜谱：Phira / Phigros 来源切换、关键词搜索框、本地曲库条目与“搜相关谱面”按钮" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-17-connect.png" alt="连接 · RKS：左侧 TapTap 连接与二维码说明，右侧本地 RKS 起始值、本地提升与保存按钮" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-18-friends.png" alt="好友与社团：当前谱面卡片、同机双打/单人游玩、局域网开房/加入表单与好友列表" width="70%">
</p>

<p align="center">
  <img src="./doc/img/app/app-19-local-duo-p1.png" alt="同机双打 P1 窗口：A S D F 键位、顶部对手 6666 分与 1 连击、音符与判定线" width="46%">
  <img src="./doc/img/app/app-19-local-duo-p2.png" alt="同机双打 P2 窗口：J K L ; 键位、6666 分与 1 连击、命中特效、对手 0 分" width="46%">
</p>

上图为 `--local-duo-test` 自动跑通的双窗口同机双打画面（左 P1、右 P2）；操作与限制见[社区与联机指南](doc/guides/community-guide.md)。

## 快速开始

### 环境要求

| 项 | 版本 / 说明 |
| :--- | :--- |
| 操作系统 | Windows 10 19044+ 或 Windows 11（当前验证环境为 Windows 10 19044 虚拟机） |
| 工具链 | MinGW-w64 g++ 16.2、CMake 3.24+、Ninja；`SDL3_DIR` 可覆盖为外部 SDL3 |
| 图形 | OpenGL 3.3 Core；仅有 GDI Generic 1.1 的虚拟机需自备 Mesa llvmpipe（见“常见问题”） |
| 音频 | 默认播放设备（WASAPI）；设备不可用时拒绝进入游玩，不用假时钟替代 |
| 第三方依赖 | 已随仓库提供，无需联网下载 |

### 获取与运行

```bash
git clone https://github.com/CookieTZH/RasterBeat.git RasterBeat
cd RasterBeat
cmake --preset default
cmake --build --preset default
ctest --test-dir build --output-on-failure
.\build\rasterbeat.exe
```

成功标志：构建无错误、CTest 全部通过（10 组：chart / game / audio / render / phigros_select_smoke / respack / integration / room / profile / search）；随后出现 **Phigros 风格选歌页**。本地/备份列出 11 个条目：6 首 Phira 社区演示曲 + 官方《Chronologika》IN/HD 验证谱 + 3 首原创演示曲（默认选中《人是猫》）；公开克隆与发布包只列出 3 首原创：**Glass Current**、**Neon Raster**、**Signal Horizon**（发布包不含社区曲）。点左上返回箭头进入 Fluent 谱面库，点“设置”进入 Fluent 设置页。

> [!WARNING]
>
> 直接运行 exe 前，请确认 `SDL3.dll`、`assets/` 与 `resources/` 位于 `rasterbeat.exe` 同一目录——构建后会自动复制；只复制 exe 无法启动。U 盘备份中的 `build/` 已包含这些文件与 Mesa 软渲染 DLL，可直接运行。受限环境下若 CTest 因临时目录不可写失败，可用 `RB_ROOM_TEST_TMP` / `RB_PROFILE_TEST_TMP` / `RB_SEARCH_TEST_TMP` 指向可写目录，或先设置 `TEMP`/`TMP`。

也可用 `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` 手动配置。首次启动不写仓库：设置、用户曲库、成绩与用户资源包在 `%APPDATA%\CookieTZH\RasterBeat\`。

### 直接运行发布包（Windows 便携版）

GitHub Releases 的 `v0.2.0dev1` 提供两种下载（SHA256 见各包同名 `.sha256` 与 Release 说明）：

| 文件 | 说明 |
| :--- | :--- |
| `RasterBeat-v0.2.0dev1-portable.exe` | **单文件纯 exe**（约 39 MB）：把 `rasterbeat.exe`、`SDL3.dll`、`assets/`、`resources/` 与许可证全部内嵌。放到任意目录或 U 盘双击即可游玩，无需解压、无需安装、不写注册表；首次启动解压到 `%LOCALAPPDATA%\RasterBeat\portable\v0.2.0dev1-<哈希>\`，之后复用该缓存（损坏会自动重解压）。命令行参数原样透传，如 `RB-Portable.exe --version`、`--page manager`。 |
| `RasterBeat-v0.2.0dev1-win64.zip` | 绿色压缩包（约 53 MB）：解压后进入单一顶层目录 `RasterBeat-v0.2.0dev1-win64\`，双击 `rasterbeat.exe` 运行；需保留同目录的 `SDL3.dll`、`assets/` 与 `resources/`。 |

两个包内容一致：含 5 套社区资源包，**不含** 6 首社区演示曲，只列出 3 首原创演示曲；运行需要 OpenGL 3.3 Core 驱动，仅有 GDI 的虚拟机请自备 Mesa（见“常见问题”）。

### 发布构建与打包（维护者）

```powershell
cmake --preset default
cmake --build --preset default
ctest --test-dir build --output-on-failure
# 绿色压缩包：本机构建用 build；U 盘工作区用 build_agent / build_lead
pwsh -NoProfile -File scripts\package_release.ps1 -Version 0.2.0dev1 -BuildDir build_lead
# 单文件纯 exe（内嵌运行时与资源，约 39 MB）
pwsh -NoProfile -File scripts\build_portable.ps1 -Version 0.2.0dev1 -BuildDir build_lead
```

`package_release.ps1` 会校验 `rasterbeat.exe --version` 必须为 `RasterBeat v0.2.0dev1`，在 `out\` 生成 zip、`.sha256` 与 `release-draft\` 打包内容；`build_portable.ps1` 复用同一构建目录，把运行时、资源与许可证压成 payload 并用 `windres` 嵌入 `scripts\portable_launcher\`（C + Win32 API，调用系统自带 `tar.exe` 解压），产出 `out\RasterBeat-v0.2.0dev1-portable.exe` 与 `.sha256`。`scripts\package_release.ps1`、`scripts\build_portable.ps1`、`scripts\portable_launcher\` 均已入库，`out/` 为本地生成物不提交；`out\verify-release.ps1`、`out\publish-release.ps1` 是早期本地脚本，未入库，发布时按本文件说明用 `git tag` + GitHub Release 上传。

### 操作速查

| 操作 | 按键 / 动作 |
| :--- | :--- |
| 选歌页选曲 | 点击列表行；滚轮上下滚动；右侧图标与底部难度格显示实际难度；点击排序条循环 默认 / 难度 / 名称 |
| 选歌页玩家条 | 点击右上玩家条或右下圆形小头像折叠/展开名称 |
| 选歌页开始 / 返回 | 点击右下“开始”（2s 转场后进入游玩）；左上返回箭头回 Fluent 谱面库；`Esc` 返回曲库；设置进 Fluent 设置页 |
| 击打 Tap / Flick / Hold 头 | `D` `F` `J` `K` `Space`（任意键匹配当前时间窗内最近的未判定音符） |
| 鼠标 / 触摸 | 左键或触摸；指针横向位置参与匹配，时间距离优先 |
| 按住 Hold | 保持按键/指针直到长按结束；提前松手尾判 Miss |
| 暂停 / 继续 | `Esc` 或左上暂停按钮 |
| 自动演示 | **设置 → 游玩 → 自动演示**；也可用 `--autoplay` / `--autoplay-run`（自动演示不写选歌成绩） |
| 重开 / 退出 | 暂停或结算遮罩中的 **重新开始** / **返回选歌**（从选歌进入）或 **返回谱面库**（从曲库进入） |
| 搜索并导入社区谱面 | 侧栏 **Manager · 搜谱** → 选 Phira / Phigros → 输入关键词 → **搜索** → **获取并导入** → **定位到选歌页**；本地条目可 **搜相关谱面** | 导入复制到用户曲库；失败提示不覆盖已有谱面 |
| 本地 RKS / TapTap 连接 | 侧栏 **连接 · RKS** → 输入起始值（0–100）→ **保存起始值**；可选 **连接 TapTap** 扫码确认身份 | 只做本地估算；不上传成绩、不保存授权凭证 |
| 同机双打 | 侧栏 **好友与社团** → **同机双打 · 打开第二窗口**；P1 `A` `S` `D` `F`，P2 `J` `K` `L` `;` | 双窗口共享音频时钟；3 秒倒计时后开始 |
| 局域网联机 | **好友与社团** → 填房主局域网 IPv4 → **创建房间** / 输入六位房间码 → **加入房间** | 双方需同曲同音频；仅私有 IPv4；断线或切出退出对战 |

完整步骤（选歌、导入社区谱面、设置、资源包、命令行截图）见[主指引](doc/guide.md)与[选歌界面指引](doc/guides/song-select-guide.md)。

## 接入社区内容

| 内容 | 支持情况 | 入口 |
| :--- | :--- | :--- |
| 官方 Phigros 谱面 | v3 / v1 JSON；四类音符、移动/旋转/透明度/速度、长按、fake、offset | 导入 `.pez` / 文件夹，或 `assets/charts/` 只读库 |
| RPE / `.pez` | 常见子集：META、BPMList、bpmfactor、eventLayers、四类音符、1–29/101 缓动与贝塞尔、easingLeft/Right | 导入 `.pez` / `.zip` / 文件夹 |
| Kipphi KPA、PEC `.pec` | 暂不支持；KPA 会识别并给出明确错误；社区候选中的 PEC 文本谱面未收录 | 先转换为官方 JSON 或 RPE/PEZ |
| 社区演示曲与官方验证谱 | 本地/备份 8 个目录（6 首 Phira 社区曲 + 官方 Phigros《Chronologika》IN/HD 验证谱，本地共 11 个条目）；均未获再分发许可，不进入公开仓库与发布包 | `assets/charts/community-*`（已 gitignore，仅本地/U 盘） |
| 在线搜谱（Phira / Phigros） | 站内搜索、详情（系统浏览器）、获取并导入 `.pez`、导入后定位到选歌页；PEC 文本谱面不收录；后台线程执行 | 侧栏 **Manager · 搜谱** |
| 本地 RKS 与 TapTap 连接 | 本地估算（27 常规 + 3 完美槽位，70% 准确率门槛，自动演示不计）；TapTap 扫码仅确认身份、不保存凭证、不上传成绩、不同步 RKS | 侧栏 **连接 · RKS**；`local-rks.json` |
| 好友 / 局域网联机 / 同机双打 | 6 位房间码、仅私有 IPv4、同曲同音频、实时分数/连击/进度与结算；双窗口 P1 `A S D F` / P2 `J K L ;`；低配需先确认「已了解后果」 | 侧栏 **好友与社团**；`settings.json` 的 `club` |
| 社区资源包（Phira / prpr 格式） | 贴图与命中特效皮肤；Hold 与打击音暂保持内置 | 设置页 **资源包**；用户目录 `respacks/` 或仓库自带 `assets/presets/`（5 套，自 v0.1.0dev3 起随仓库与发行包分发） |
| 曲库元数据 | `info.txt` / `info.yml` 中英文键、BOM、引号、注释、全角冒号；选歌扩展键 `EZRanking/HDRanking/INRanking/ATRanking/SliceAudioStart` | 与谱面同目录 |

谱面字段、坐标与已知边界见[谱面格式参考](doc/reference/chart-format.md)；资源包用法与版权边界见[资源包指南](doc/guides/resource-pack-guide.md)；选歌页与社区曲的边界见[选歌界面指引](doc/guides/song-select-guide.md)与[素材来源与许可](assets/NOTICE-来源与许可.md)。

## 查看项目结构

```text
RasterBeat/
├─ CMakeLists.txt / CMakePresets.json
├─ README.md / CHANGELOG.md
├─ src/
│  ├─ app/          页面、状态机、玩法 HUD、同机双打窗口、截图与自动演示
│  ├─ audio/        SDL3 音频回调 + miniaudio 解码 + 音频主时钟
│  ├─ chart/        官方/RPE/PEZ 解析、曲库扫描与导入
│  ├─ community/    在线搜谱、本地 RKS/TapTap、局域网房间协议与匹配
│  ├─ core/         Motion 动效曲线与 JSON 辅助
│  ├─ game/         确定性判定、Hold、自动事件队列、计分
│  ├─ phi/          下一阶段 Phira 风格界面接口契约（未接入构建）
│  ├─ phigros/      Phigros 风格选歌：目录/成绩/布局/输入/预览/转场/绘制
│  ├─ platform/     SDL 窗口 + GL 上下文、DWM、Mesa 适配
│  ├─ render/       OpenGL 3.3 批处理渲染器、字体/图标、纹理、截图、斜切原语
│  ├─ respack/      社区资源包解析与图集几何
│  └─ ui/           Fluent 3 主题、控件与动效
├─ assets/          原创演示曲/封面/谱面、图标、本地社区曲（charts/community-* 不入库）、社区资源包（presets/，随仓库分发）
├─ resources/       app.rc、manifest、窗口图标
├─ scripts/         资产生成、截图、U 盘备份
├─ tests/           chart / game / audio / render / phigros_select / respack / integration / room / profile / search 测试
├─ doc/             文档地图、规范、指引、参考、开发文档、ADR 与截图
└─ third_party/     SDL3、miniaudio、stb、nlohmann/json、miniz、qrcodegen 与许可
```

## 查看三方依赖

| 依赖 | 用途 | 主页 |
| :--- | :--- | :--- |
| SDL3 3.4.22 | 窗口、输入、音频设备与平台适配 | [SDL](https://www.libsdl.org/) |
| miniaudio | WAV / MP3 / OGG / FLAC 解码 | [miniaudio](https://github.com/mackron/miniaudio) |
| stb | 图像、字体栅格化、PNG 写出、Vorbis 解码 | [stb](https://github.com/nothings/stb) |
| nlohmann/json | 谱面与设置 JSON | [nlohmann/json](https://github.com/nlohmann/json) |
| miniz 3.1.2 | `.pez` / `.zip` 解包 | [miniz](https://github.com/richgel999/miniz) |

第三方许可文本位于 `third_party/licenses/` 与 `third_party/SDL3/share/licenses/`；素材来源与署名见[素材来源与许可](assets/NOTICE-来源与许可.md)。

## 当前里程碑与路线图

当前构建已实现：**Phigros 风格选歌页**（默认启动、实际难度联动、排序、曲绘/署名/小头像、15 秒预览、成绩记录与 `NEW`、2s 转场、返回流）、斜切平行四边形/图片裁切/多边形渲染原语、Fluent 3 谱面库/设置/关于/游玩页面、音频主时钟、确定性判定与计分、自动演示、暂停/重开/结算、官方与 RPE/PEZ 谱面读取、本地资源包切换与基础皮肤、3 首原创演示曲（公开仓库）、6 首 Phira 社区演示曲与官方《Chronologika》IN/HD 验证谱（本地/U 盘备份）、截图与自动演示验证；v0.2.0dev1 新增 **Manager 在线搜谱（Phira / Phigros）与导入、连接 · 本地 RKS 与 TapTap 扫码确认、好友与社团、局域网联机房间、同机双打双窗口、低配门槛**，`ctest` 扩至 10 组。

规划中（**当前构建未实现**，不要按已存在使用）：

- 节点式玩法编辑器、节点类型参考与运行时图执行。
- Lua 谱面扩展与自定义节点。
- 谱面编辑器（时间轴、判定线/音符编辑、音频波形）与作品打包。
- 将一个曲目目录内的多张谱面合并为同一选歌条目（当前一张谱面对应一个条目）。
- TapTap 成绩/官方 RKS 同步（当前只有本地估算与扫码确认身份）、玩家资料页、排行/分享、延迟校准向导；成绩已本地持久化。
- 资源包 Hold 图集与打击音播放、更多 RPE 特性、KPA / PEC 解析。
- **Phira 风格界面/交互对齐：** 规格与接口契约已归档到[Phira 界面对齐参考规格](doc/reference/phira-ui-spec.md)与 `src/phi/`；斜切/多边形原语已在 `src/render` 落地，但离屏渲染目标、多边形/扇形裁剪、字体槽等仍需补齐；当前选歌页已落地 Phigros 风格，其余页面保留 Fluent 3；是否全站 Phira 化待评审，下一轮界面演进见[UI 大调整方案](doc/dev/ui-overhaul-plan.md)。

已知边界：当前仅验证 Mesa llvmpipe 软件渲染环境；真实 GPU、非 100% DPI 与多显示器未实测；选歌页触摸滑动未实现（鼠标点击/滚轮可用）；同一曲目的不同谱面目前分别显示；社区演示曲未获再分发许可，仅本地/U 盘备份；社区资源包自 v0.1.0dev3 起随仓库/发行包分发（版权归各作者、保留署名与来源）；选歌页 App 级“真实鼠标点击开始→2s 转场→游玩”未做单一自动化 E2E（屏幕层与 App 层分别覆盖，见[选歌界面指引](doc/guides/song-select-guide.md)）；局域网联机仅经 `room_tests` 与房间界面冒烟，未做两台真实设备跨机实测；TapTap 扫码未在真实 Client ID 下实测；搜谱依赖 Phira / Phigros 外部公开来源，离线时给出失败提示且不缓存结果；节点式玩法、编辑器与打包未实现。v0.2.0dev1 的社区/联机批次与并入的 v0.1.0dev4 修复批次见 [CHANGELOG](CHANGELOG.md)。详见[文档地图](doc/README.md)。

## 参与贡献

提交前先阅读[文档格式规范](doc/STYLE.md)，文档改动按第 12 节评审清单自检。玩法、谱面格式、选歌界面或公开接口的改动，需随代码同批更新 `doc/reference/` 或 `doc/dev/` 下的对应文档，并在 `doc/README.md` 登记。涉及社区演示曲、社区资源包与素材时，先确认[素材来源与许可](assets/NOTICE-来源与许可.md)的再分发边界；`assets/charts/community-*` 不得进入公开仓库；`assets/presets/` 自 v0.1.0dev3 起随仓库分发并保留署名与来源。

## 查看许可说明

本项目许可证尚未确定，仓库暂无 `LICENSE`。许可证名称与商用范围确定后，本节补充许可证名称、可用范围和 `LICENSE` 链接。第三方依赖的许可证文本位于 `third_party/licenses/`；`assets/presets/` 下的 5 套社区资源包自 v0.1.0dev3 起随仓库与 dev 发行包一并分发，版权归各作者所有、保留署名与来源（详见 `assets/NOTICE-来源与许可.md`）。

## 发布前核对

发布前逐项确认以下内容。

- [ ] 仓库地址、支持平台、工具链、构建与启动命令已按当前构建填写，`<...>` 占位已全部替换。
- [ ] `LICENSE` 已加入仓库，许可证名称与“查看许可说明”一节一致。
- [ ] 界面截图与主指引、专题指引、参考手册、开发者文档已补齐，并在文档地图登记。
- [ ] 图标与截图位于 `doc/img/`，截图不含个人信息。
- [x] 5 套社区资源包（`assets/presets/`）已随仓库与发行包分发；来源、署名与授权提示记录在 `assets/NOTICE-来源与许可.md` 与 `presets.json`（维护者决定，版权归原作者）。
- [ ] 社区演示曲（`assets/charts/community-*`）未进入公开仓库；发行前逐曲取得许可或替换为自有素材。
- [ ] 源码与资源目录已落地，本文目录树已同步更新。
- [ ] 所有站内链接可点，本页与文档地图的适用版本一致。
- [ ] `ctest --test-dir build --output-on-failure` 全部通过（10 组）；`--autoplay-run` 报告 AP / 1,000,000；`--local-duo-test` 输出 `[duo] PASS`；选歌页 1440×780 / 1280×800 与 Manager / 连接 / 好友 / 同机双打截图与日志已归档。
- [ ] U 盘工作目录备份已按[备份与恢复](doc/dev/backup.md)执行并校验；备份含社区曲与资源包、公开仓库不含社区曲（资源包自 v0.1.0dev3 起随仓库）。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版，按 README 模板与文档格式规范起草 | — |
| 2026-12-16 | v0.1.0-dev | 填入当前可运行构建：读谱/游玩、Fluent 3 UI、社区谱面/资源包、截图与构建命令 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 新增默认 Phigros 风格选歌页、斜切渲染原语、四难度/成绩/预览/转场、6 首 Phira 社区演示曲（本地-only）与截图；补齐选歌指南/规格实现说明，接入社区曲边界 | lead |
| 2026-12-18 | v0.1.0dev3 | 修复批次：Hold 判定/暂停、贴图与渲染、音频状态与解码、资源包/曲库安全、构建脚本；并入 v0.1.0-dev.2 的选歌页与社区曲/预设；5 套预设随仓库与发行包分发；版本号改为 `0.1.0dev3`；本地验证库新增官方《Chronologika》IN/HD 验证谱（本地共 11 个条目）；详见 `CHANGELOG.md` | lead |
| 2026-12-19 | v0.2.0dev1 | 新增 Manager 在线搜谱（Phira / Phigros）与导入、连接 · 本地 RKS 与 TapTap 扫码确认、好友与社团、局域网联机房间、同机双打双窗口、低配门槛；设置与 CLI 增加 `manager/connect/friends`、`--local-duo-test`；`ctest` 扩至 10 组；并入 dev4 批次（真实鼠标/触摸命中、移除流速设置、RPE 负 alpha 隐藏音符、选歌真实难度、移除谱面库游玩入口）；新增社区与联机指南与截图；详见 `CHANGELOG.md` | lead |

## 相关文档

- [文档地图](doc/README.md)
- [主指引](doc/guide.md)
- [选歌界面指引](doc/guides/song-select-guide.md)
- [社区与联机指南](doc/guides/community-guide.md)
- [Phigros 风格选歌界面规格](doc/reference/phigros-web-ui-spec.md)
- [谱面格式参考](doc/reference/chart-format.md)
- [架构概览](doc/dev/architecture.md)
- [素材来源与许可](assets/NOTICE-来源与许可.md)
