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
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 快照
>
> 当前可运行构建聚焦“Phigros 风格选歌 + 读谱 + 游玩 + Fluent 3 页面 + 社区谱面/资源包”；节点式玩法编辑器、Lua 扩展、谱面编辑器与打包仍在规划中，命令以当前构建为准。

本页说明 RasterBeat 当前构建的定位、能力与起步方式；字段、格式与模块说明从[文档地图](doc/README.md)进入。

## 了解 RasterBeat

RasterBeat 的长期目标是面向节奏游戏创作者的玩法引擎：用节点与连线组织玩法逻辑，把谱面、音频与判定线放在同一时间轴上编辑，并打包成可运行作品。

当前 **v0.1.0dev3** 是第一步里程碑的稳定版（含 v0.1.0-dev.2 的选歌页与本次修复批次）：一个 Windows 原生、可游玩的 Phigros 读谱器。它用 **音频时钟作为唯一主时钟**、以确定性判定运行谱面，保留 Phigros 的玩法区域（暂停、连击、分数、进度条、判定线与音符）；启动默认进入 **Phigros 风格选歌界面**（斜切平行四边形、模糊曲绘背景、四难度联动、15 秒预览与成绩记录），其余页面采用 Fluent 3 与 Windows 11 官方动效；能够导入官方格式与社区 RPE/PEZ 谱面，也支持可选的社区资源包皮肤。

演示曲目：公开仓库保留 3 首原创演示曲；本地工作区与 U 盘备份另含 6 首 **Phira 社区演示曲**（《人是猫》等，未获再分发许可，不进入公开仓库）与 2 张官方 Phigros《Chronologika（天文钟）》验证谱（IN Lv.13 / HD Lv.9，2026-12-18 加入，本地验证用、不进入公开仓库），因此本地选歌页默认显示 11 个条目（6 首 Phira 社区曲 + Chronologika IN/HD + 3 首原创）；公开克隆只显示 3 首原创与用户导入曲。详见[选歌界面指引](doc/guides/song-select-guide.md)与[素材来源与许可](assets/NOTICE-来源与许可.md)。

## 查看当前能力

#### 🎵 Phigros 风格选歌

- **默认启动页：** 全屏无侧栏；`skewX(-15°)` 平行四边形容器、内容正放；全屏模糊曲绘背景 + 0.3s 交叉过渡；左侧可滚动曲目列表、右侧大曲绘、四难度线性图标 + 选中光束、曲绘署名、圆形小头像、底部详情条与开始按钮。
- **联动与操作：** 点击行选曲；点击难度图标或底部四格切 EZ / HD / IN / AT（两处同步、列表所有行定数刷新）；排序 默认 / 难度 / 名称；玩家条点击折叠/展开；滚轮滚动无滚动条；2s 斜切转场后开始游玩。
- **预览与成绩：** 选曲自动播放 15 秒循环预览（1s 淡入淡出，跟随音乐音量）；成绩按曲目+难度写入 `records.json`，未游玩显示 `0000000` / `00.00%` / `NEW`；自动演示不写成绩。
- **返回流：** 返回箭头回 Fluent 谱面库，设置进 Fluent 设置页；从选歌页开始游玩后，暂停/结算返回“返回选歌”并保留选中曲目/难度与本次成绩。

#### 🎯 读谱与游玩

- **曲库与导入：** 公开仓库内置 3 首原创演示曲；本地/备份另含 6 首 Phira 社区演示曲与 2 张官方《Chronologika》验证谱（`assets/charts/community-*`，8 个目录，本地-only）；支持导入 `.pez` / `.zip` 与谱面文件夹，自动合并 `info.txt` / `info.yml` 元数据，导入失败不污染曲库。
- **游玩：** 键盘 `D` `F` `J` `K` `Space` 与鼠标/触摸；Tap、Drag、Hold、Flick 四类音符；连击、7 位分数、准确率与 AP / FC / CLEAR 结算。
- **自动演示：** 设置中开启后全自动 Perfect，仍走完整判定与结算，适合读谱与展示。
- **暂停与重开：** `Esc` 或左上按钮暂停，音频时钟冻结；可继续、重新开始或返回曲库。

#### 🎛 界面与动效

- **Fluent 3 界面：** 深色 / 浅色主题、圆角层级、阴影与模糊封面背景；谱面库、设置、关于与游玩四个 Fluent 页面（与选歌页两套视觉可切换，详见[选歌界面指引](doc/guides/song-select-guide.md)）。
- **Windows 11 动效：** 使用 Direct Entrance、Existing Elements、Gentle Exit、Fade 与 Strong Entrance 曲线与 250 / 167 / 83 ms 时长；支持“减少动效”。
- **社区资源包：** 设置页可切换资源包（含随仓库/发行包分发的 5 套社区预设）；替换 Tap / Drag / Flick 贴图与 Perfect / Good 命中特效，缺失时回退内置绘制；Hold 与打击音暂保持内置。

#### ⚙️ 运行基础

- **音频主时钟：** 歌曲时间由 SDL3 音频回调实际消费的 PCM 帧推导；暂停冻结、恢复续播、静音回退，判定不读取墙上时钟。
- **确定性判定：** 判定窗口 ±80 / ±160 / ±180 ms，按时间优先的自动事件队列与固定匹配顺序；同一输入序列在不同帧率/推进分块下结果一致。
- **依赖随仓库提供：** SDL3、miniaudio、nlohmann/json、miniz 与 stb 位于 `third_party/`，构建无需联网。

## 浏览界面截图

启动默认进入 **Phigros 风格选歌页**（1440×780 主验收尺寸；默认 1280×800 同样可用，见 `app-13-songselect-1280x800.png`）。以下截图来自本地演示环境：选歌页与谱面库包含 6 首 Phira 社区演示曲（仅本地/U 盘备份保留，公开 Git 仓库不包含；公开克隆只显示 3 首原创演示曲）。截图拍摄于 2026-12-17 的本地 9 条目阶段（6 首 Phira 社区曲 + 3 首原创）；12-18 起本地验证库另含《Chronologika》IN/HD 两个条目（本地共 11 个条目），截图未重拍。

<p align="center">
  <img src="./doc/img/app/app-10-songselect-1440x780.png" alt="Phigros 风格选歌页 1440×780：左上返回/排序/设置条，左侧黑色斜带列出六首社区演示曲（人是猫选中，白色难度块 8 EZ），右侧黄色大曲绘、四难度线性图标与青白光束、曲绘署名、圆形小头像，底部 8 EZ / 10 HD / 12 IN / 13 AT 与 0000000 · 00.00% · NEW，右下开始按钮" width="92%">
</p>

<p align="center">
  <img src="./doc/img/app/app-11-songselect-in.png" alt="已游玩状态：选中 Glass Current、IN 难度（红色选中格），底部显示 0987654 与 98.76%，列表所有行的难度数字同步为 IN 定数" width="92%">
</p>

已游玩示例由 `--demo-records` 内存种子提供（不写盘、不覆盖真实成绩）；真实手玩结果按曲目+难度写入 `%APPDATA%\CookieTZH\RasterBeat\records.json`。更多选歌截图：[1280×800](doc/img/app/app-13-songselect-1280x800.png) · [名称排序 + AT](doc/img/app/app-14-songselect-sort-name.png) · [AT 已游玩](doc/img/app/app-15-songselect-at.png)。操作与数据说明见[选歌界面指引](doc/guides/song-select-guide.md)。

Fluent 3 页面继续承载谱面库、设置、关于与游玩；从选歌页返回箭头或侧栏“选歌”在两套界面间切换：

<p align="center">
  <img src="./doc/img/app/app-01-library-dark.png" alt="Fluent 3 谱面库（本地 9 首：社区 6 首 + 原创 3 首）：左侧导航含选歌/谱面库/设置/关于，中间卡片网格，右侧选中谱面详情与开始游玩" width="70%">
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

成功标志：构建无错误、CTest 全部通过（7 组：chart / game / audio / render / phigros_select_smoke / respack / integration）；随后出现 **Phigros 风格选歌页**。本地/备份列出 11 个条目：6 首 Phira 社区演示曲 + 官方《Chronologika》IN/HD 验证谱 + 3 首原创演示曲（默认选中《人是猫》）；公开克隆与发布包只列出 3 首原创：**Glass Current**、**Neon Raster**、**Signal Horizon**（发布包不含社区曲）。点左上返回箭头进入 Fluent 谱面库，点“设置”进入 Fluent 设置页。

> [!WARNING]
>
> 直接运行 exe 前，请确认 `SDL3.dll`、`assets/` 与 `resources/` 位于 `rasterbeat.exe` 同一目录——构建后会自动复制；只复制 exe 无法启动。U 盘备份中的 `build/` 已包含这些文件与 Mesa 软渲染 DLL，可直接运行。

也可用 `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` 手动配置。首次启动不写仓库：设置、用户曲库、成绩与用户资源包在 `%APPDATA%\CookieTZH\RasterBeat\`。

### 直接运行发布包（Windows 便携版）

发布包为 `out\RasterBeat-v0.1.0dev3-win64.zip`（SHA256 见同名 `.sha256`，说明见 `out\release-notes-v0.1.0dev3.md`）：解压后进入单一顶层目录 `RasterBeat-v0.1.0dev3-win64\`，双击 `rasterbeat.exe` 即可运行，无需安装、无需工具链。发布包与公开仓库内容一致——含 5 套社区资源包、**不含** 6 首社区演示曲；运行需要 OpenGL 3.3 Core 驱动，仅有 GDI 的虚拟机请自备 Mesa（见“常见问题”）。

### 发布构建与打包（维护者）

```powershell
cmake --preset default
cmake --build --preset default
ctest --test-dir build --output-on-failure
# 打包：本机构建用 build；U 盘工作区用 build_agent
pwsh -NoProfile -File scripts\package_release.ps1 -Version 0.1.0dev3 -BuildDir build
pwsh -NoProfile -File out\verify-release.ps1    # 自包含/哈希/版本/文档校验，要求全 [OK]
pwsh -NoProfile -File out\publish-release.ps1   # 默认 dry-run；加 -Execute 才真正发布
```

`package_release.ps1` 会校验 `rasterbeat.exe --version` 必须为 `RasterBeat v0.1.0dev3`，在 `out\` 生成 zip、`.sha256`、打包报告与文件清单；`publish-release.ps1` 以 `v0.1.0dev3` 标签创建 Pre-release 并上传 zip/sha256/发布说明（凭据来自 `-Token`、`GITHUB_TOKEN`/`GH_TOKEN` 或 `git credential fill`，不落盘）。发布说明模板见 `out\release-notes-v0.1.0dev3.md`，步骤与回滚见 `out\publish-release-steps.md`；`scripts\package_release.ps1` 已入库，`out/` 为本地生成物不提交。

### 操作速查

| 操作 | 按键 / 动作 |
| :--- | :--- |
| 选歌页选曲 | 点击列表行；滚轮上下滚动；点击难度图标或底部四格切 EZ / HD / IN / AT；点击排序条循环 默认 / 难度 / 名称 |
| 选歌页玩家条 | 点击右上玩家条或右下圆形小头像折叠/展开名称 |
| 选歌页开始 / 返回 | 点击右下“开始”（2s 转场后进入游玩）；左上返回箭头回 Fluent 谱面库；`Esc` 返回曲库；设置进 Fluent 设置页 |
| 击打 Tap / Flick / Hold 头 | `D` `F` `J` `K` `Space`（任意键匹配当前时间窗内最近的未判定音符） |
| 鼠标 / 触摸 | 左键或触摸；指针横向位置参与匹配，时间距离优先 |
| 按住 Hold | 保持按键/指针直到长按结束；提前松手尾判 Miss |
| 暂停 / 继续 | `Esc` 或左上暂停按钮 |
| 自动演示 | **设置 → 游玩 → 自动演示**；也可用 `--autoplay` / `--autoplay-run`（自动演示不写选歌成绩） |
| 重开 / 退出 | 暂停或结算遮罩中的 **重新开始** / **返回选歌**（从选歌进入）或 **返回谱面库**（从曲库进入） |

完整步骤（选歌、导入社区谱面、设置、资源包、命令行截图）见[主指引](doc/guide.md)与[选歌界面指引](doc/guides/song-select-guide.md)。

## 接入社区内容

| 内容 | 支持情况 | 入口 |
| :--- | :--- | :--- |
| 官方 Phigros 谱面 | v3 / v1 JSON；四类音符、移动/旋转/透明度/速度、长按、fake、offset | 导入 `.pez` / 文件夹，或 `assets/charts/` 只读库 |
| RPE / `.pez` | 常见子集：META、BPMList、bpmfactor、eventLayers、四类音符、1–29/101 缓动与贝塞尔、easingLeft/Right | 导入 `.pez` / `.zip` / 文件夹 |
| Kipphi KPA、PEC `.pec` | 暂不支持；KPA 会识别并给出明确错误；社区候选中的 PEC 文本谱面未收录 | 先转换为官方 JSON 或 RPE/PEZ |
| 社区演示曲与官方验证谱 | 本地/备份 8 个目录（6 首 Phira 社区曲 + 官方 Phigros《Chronologika》IN/HD 验证谱，本地共 11 个条目）；均未获再分发许可，不进入公开仓库与发布包 | `assets/charts/community-*`（已 gitignore，仅本地/U 盘） |
| 社区资源包（Phira / prpr 格式） | 贴图与命中特效皮肤；Hold 与打击音暂保持内置 | 设置页 **资源包**；用户目录 `respacks/` 或仓库自带 `assets/presets/`（5 套，自 v0.1.0dev3 起随仓库与发行包分发） |
| 曲库元数据 | `info.txt` / `info.yml` 中英文键、BOM、引号、注释、全角冒号；选歌扩展键 `EZRanking/HDRanking/INRanking/ATRanking/SliceAudioStart` | 与谱面同目录 |

谱面字段、坐标与已知边界见[谱面格式参考](doc/reference/chart-format.md)；资源包用法与版权边界见[资源包指南](doc/guides/resource-pack-guide.md)；选歌页与社区曲的边界见[选歌界面指引](doc/guides/song-select-guide.md)与[素材来源与许可](assets/NOTICE-来源与许可.md)。

## 查看项目结构

```text
RasterBeat/
├─ CMakeLists.txt / CMakePresets.json
├─ README.md / CHANGELOG.md
├─ src/
│  ├─ app/          页面、状态机、玩法 HUD、截图与自动演示
│  ├─ audio/        SDL3 音频回调 + miniaudio 解码 + 音频主时钟
│  ├─ chart/        官方/RPE/PEZ 解析、曲库扫描与导入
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
├─ tests/           chart / game / audio / render / phigros_select / respack / integration 测试
├─ doc/             文档地图、规范、指引、参考、开发文档、ADR 与截图
└─ third_party/     SDL3、miniaudio、stb、nlohmann/json、miniz 与许可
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

当前构建已实现：**Phigros 风格选歌页**（默认启动、四难度联动、排序、曲绘/署名/小头像、15 秒预览、成绩记录与 `NEW`、2s 转场、返回流）、斜切平行四边形/图片裁切/多边形渲染原语、Fluent 3 谱面库/设置/关于/游玩页面、音频主时钟、确定性判定与计分、自动演示、暂停/重开/结算、官方与 RPE/PEZ 谱面读取、本地资源包切换与基础皮肤、3 首原创演示曲（公开仓库）、6 首 Phira 社区演示曲与官方《Chronologika》IN/HD 验证谱（本地/U 盘备份）、截图与自动演示验证。

规划中（**当前构建未实现**，不要按已存在使用）：

- 节点式玩法编辑器、节点类型参考与运行时图执行。
- Lua 谱面扩展与自定义节点。
- 谱面编辑器（时间轴、判定线/音符编辑、音频波形）与作品打包。
- 一个曲目目录对应四难度独立谱面的映射（当前四难度共用同一张可玩谱面）。
- 在线曲库/排行/分享、玩家资料页、真实 rks 计算与延迟校准向导；成绩已本地持久化。
- 资源包 Hold 图集与打击音播放、更多 RPE 特性、KPA / PEC 解析。
- **Phira 风格界面/交互对齐：** 规格与接口契约已归档到[Phira 界面对齐参考规格](doc/reference/phira-ui-spec.md)与 `src/phi/`；斜切/多边形原语已在 `src/render` 落地，但离屏渲染目标、多边形/扇形裁剪、字体槽等仍需补齐；当前选歌页已落地 Phigros 风格，其余页面保留 Fluent 3；是否全站 Phira 化待评审，下一轮界面演进见[UI 大调整方案](doc/dev/ui-overhaul-plan.md)。

已知边界：当前仅验证 Mesa llvmpipe 软件渲染环境；真实 GPU、非 100% DPI 与多显示器未实测；选歌页触摸滑动未实现（鼠标点击/滚轮可用）；四难度共用同一可玩谱面；社区演示曲未获再分发许可，仅本地/U 盘备份；社区资源包自 v0.1.0dev3 起随仓库/发行包分发（版权归各作者、保留署名与来源）；选歌页 App 级“真实鼠标点击开始→2s 转场→游玩”未做单一自动化 E2E（屏幕层与 App 层分别覆盖，见[选歌界面指引](doc/guides/song-select-guide.md)）；节点式玩法、编辑器与打包未实现。本次 v0.1.0dev3 的修复批次（Hold 判定与暂停、贴图缓存/渲染、音频状态与解码、资源包/曲库安全、构建脚本）见 [CHANGELOG](CHANGELOG.md)。详见[文档地图](doc/README.md)。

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
- [ ] `ctest --test-dir build --output-on-failure` 全部通过（7 组）；`--autoplay-run` 报告 AP / 1,000,000；选歌页 1440×780 / 1280×800 截图与日志已归档。
- [ ] U 盘工作目录备份已按[备份与恢复](doc/dev/backup.md)执行并校验；备份含社区曲与资源包、公开仓库不含社区曲（资源包自 v0.1.0dev3 起随仓库）。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版，按 README 模板与文档格式规范起草 | — |
| 2026-12-16 | v0.1.0-dev | 填入当前可运行构建：读谱/游玩、Fluent 3 UI、社区谱面/资源包、截图与构建命令 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 新增默认 Phigros 风格选歌页、斜切渲染原语、四难度/成绩/预览/转场、6 首 Phira 社区演示曲（本地-only）与截图；补齐选歌指南/规格实现说明，接入社区曲边界 | lead |
| 2026-12-18 | v0.1.0dev3 | 修复批次：Hold 判定/暂停、贴图与渲染、音频状态与解码、资源包/曲库安全、构建脚本；并入 v0.1.0-dev.2 的选歌页与社区曲/预设；5 套预设随仓库与发行包分发；版本号改为 `0.1.0dev3`；本地验证库新增官方《Chronologika》IN/HD 验证谱（本地共 11 个条目）；详见 `CHANGELOG.md` | lead |

## 相关文档

- [文档地图](doc/README.md)
- [主指引](doc/guide.md)
- [选歌界面指引](doc/guides/song-select-guide.md)
- [Phigros 风格选歌界面规格](doc/reference/phigros-web-ui-spec.md)
- [谱面格式参考](doc/reference/chart-format.md)
- [架构概览](doc/dev/architecture.md)
- [素材来源与许可](assets/NOTICE-来源与许可.md)
