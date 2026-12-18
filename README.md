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
> 当前可运行构建聚焦“读谱 + 游玩 + Fluent 3 UI + 社区谱面/资源包”；节点式玩法编辑器、Lua 扩展、谱面编辑器与打包仍在规划中，命令以当前构建为准。

本页说明 RasterBeat 当前构建的定位、能力与起步方式；字段、格式与模块说明从[文档地图](doc/README.md)进入。

## 了解 RasterBeat

RasterBeat 的长期目标是面向节奏游戏创作者的玩法引擎：用节点与连线组织玩法逻辑，把谱面、音频与判定线放在同一时间轴上编辑，并打包成可运行作品。

当前 **v0.1.0dev3** 是第一步里程碑的修复版本：一个 Windows 原生、可游玩的 Phigros 读谱器。它用 **音频时钟作为唯一主时钟**、以确定性判定运行谱面，保留 Phigros 的玩法区域（暂停、连击、分数、进度条、判定线与音符），其余界面采用 Fluent 3 与 Windows 11 官方动效；能够导入官方格式与社区 RPE/PEZ 谱面，也支持可选的社区资源包皮肤。

## 查看当前能力

#### 🎯 读谱与游玩

- **曲库与导入：** 内置 3 首原创演示曲；支持导入 `.pez` / `.zip` 与谱面文件夹，自动合并 `info.txt` / `info.yml` 元数据，导入失败不污染曲库。
- **游玩：** 键盘 `D` `F` `J` `K` `Space` 与鼠标/触摸；Tap、Drag、Hold、Flick 四类音符；连击、7 位分数、准确率与 AP / FC / CLEAR 结算。
- **自动演示：** 设置中开启后全自动 Perfect，仍走完整判定与结算，适合读谱与展示。
- **暂停与重开：** `Esc` 或左上按钮暂停，音频时钟冻结；可继续、重新开始或返回曲库。

#### 🎛 界面与动效

- **Fluent 3 界面：** 深色 / 浅色主题、圆角层级、阴影与模糊封面背景；曲库、设置、关于与游玩四个页面。
- **Windows 11 动效：** 使用 Direct Entrance、Existing Elements、Gentle Exit、Fade 与 Strong Entrance 曲线与 250 / 167 / 83 ms 时长；支持“减少动效”。
- **社区资源包：** 设置页可切换本地资源包；替换 Tap / Drag / Flick 贴图与 Perfect / Good 命中特效，缺失时回退内置绘制；Hold 与打击音暂保持内置。

#### ⚙️ 运行基础

- **音频主时钟：** 歌曲时间由 SDL3 音频回调实际消费的 PCM 帧推导；暂停冻结、恢复续播、静音回退，判定不读取墙上时钟。
- **确定性判定：** 判定窗口 ±80 / ±160 / ±180 ms，按时间优先的自动事件队列与固定匹配顺序；同一输入序列在不同帧率/推进分块下结果一致。
- **依赖随仓库提供：** SDL3、miniaudio、nlohmann/json、miniz 与 stb 位于 `third_party/`，构建无需联网。

## 浏览界面截图

当前构建为 1280×800 窗口；以下为深色主题实际截图，浅色主题共用同一布局（截图见 `doc/img/app/` 下的 `*-light.png`）。

<p align="center">
  <img src="./doc/img/app/app-01-library-dark.png" alt="深色主题的谱面库：左侧导航，中间三张原创演示谱卡片，右侧选中谱面的详情与开始游玩按钮" width="70%">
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

成功标志：构建无错误、CTest 全部通过；随后出现深色 **谱面库** 窗口并列出三首内置演示谱：**Glass Current**、**Neon Raster**、**Signal Horizon**。

> [!WARNING]
>
> 直接运行 exe 前，请确认 `SDL3.dll`、`assets/` 与 `resources/` 位于 `rasterbeat.exe` 同一目录——构建后会自动复制；只复制 exe 无法启动。U 盘备份中的 `build/` 已包含这些文件与 Mesa 软渲染 DLL，可直接运行。

也可用 `cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release` 手动配置。首次启动不写仓库：设置与用户曲库在 `%APPDATA%\CookieTZH\RasterBeat\`。

### 操作速查

| 操作 | 按键 / 动作 |
| :--- | :--- |
| 击打 Tap / Flick / Hold 头 | `D` `F` `J` `K` `Space`（任意键匹配当前时间窗内最近的未判定音符） |
| 鼠标 / 触摸 | 左键或触摸；指针横向位置参与匹配，时间距离优先 |
| 按住 Hold | 保持按键/指针直到长按结束；提前松手尾判 Miss |
| 暂停 / 继续 | `Esc` 或左上暂停按钮 |
| 自动演示 | **设置 → 游玩 → 自动演示**；也可用 `--autoplay` / `--autoplay-run` |
| 重开 / 退出 | 暂停或结算遮罩中的 **重新开始** / **返回谱面库** |

完整步骤（导入社区谱面、设置、资源包、命令行截图）见[主指引](doc/guide.md)。

## 接入社区内容

| 内容 | 支持情况 | 入口 |
| :--- | :--- | :--- |
| 官方 Phigros 谱面 | v3 / v1 JSON；四类音符、移动/旋转/透明度/速度、长按、fake、offset | 导入 `.pez` / 文件夹，或 `assets/charts/` 只读库 |
| RPE / `.pez` | 常见子集：META、BPMList、bpmfactor、eventLayers、四类音符、1–29/101 缓动与贝塞尔、easingLeft/Right | 导入 `.pez` / `.zip` / 文件夹 |
| Kipphi KPA、PEC `.pec` | 暂不支持；KPA 会识别并给出明确错误 | 先转换为官方 JSON 或 RPE/PEZ |
| 社区资源包（Phira / prpr 格式） | 贴图与命中特效皮肤；Hold 与打击音暂保持内置 | 设置页 **资源包**；用户目录 `respacks/` 或本地 `assets/presets/` |
| 曲库元数据 | `info.txt` / `info.yml` 中英文键、BOM、引号、注释、全角冒号 | 与谱面同目录 |

谱面字段、坐标与已知边界见[谱面格式参考](doc/reference/chart-format.md)；资源包用法与版权边界见[资源包指南](doc/guides/resource-pack-guide.md)。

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
│  ├─ platform/     SDL 窗口 + GL 上下文、DWM、Mesa 适配
│  ├─ render/       OpenGL 3.3 批处理渲染器、字体/图标、纹理、截图
│  ├─ respack/      社区资源包解析与图集几何
│  └─ ui/           Fluent 3 主题、控件与动效
├─ assets/          原创演示曲/封面/谱面、图标、社区资源包（presets/，随仓库分发）
├─ resources/       app.rc、manifest、窗口图标
├─ scripts/         资产生成、截图、U 盘备份
├─ tests/           chart / game / audio / render / respack / integration 测试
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

当前构建已实现：曲库/导入/设置/关于/游玩页面、音频主时钟、确定性判定与计分、自动演示、暂停/重开/结算、Fluent 3 主题与动效、官方与 RPE/PEZ 谱面读取、本地资源包切换与基础皮肤、截图与自动演示验证。

规划中（**当前构建未实现**，不要按已存在使用）：

- 节点式玩法编辑器、节点类型参考与运行时图执行。
- Lua 谱面扩展与自定义节点。
- 谱面编辑器（时间轴、判定线/音符编辑、音频波形）与作品打包。
- 在线曲库/排行/分享、成绩持久化与延迟校准向导。
- 资源包 Hold 图集与打击音播放、更多 RPE 特性、KPA / PEC 解析。
- **Phira 风格界面/交互对齐：** 规格与接口契约已归档到[Phira 界面对齐参考规格](doc/reference/phira-ui-spec.md)与 `src/phi/`；当前构建仍保留 Fluent 3 桌面 UI，替换按规格 P0–P5 分阶段推进，并需先补齐渲染器多边形/仿射/离屏/裁剪/字体槽能力。

已知边界：当前仅验证 Mesa llvmpipe 软件渲染环境；真实 GPU、非 100% DPI 与多显示器未实测；资源包 Hold/打击音未接入；节点式玩法、编辑器与打包未实现。详见[文档地图](doc/README.md)。

## 参与贡献

提交前先阅读[文档格式规范](doc/STYLE.md)，文档改动按第 12 节评审清单自检。玩法、谱面格式或公开接口的改动，需随代码同批更新 `doc/reference/` 或 `doc/dev/` 下的对应文档，并在 `doc/README.md` 登记。涉及社区资源包与素材时，先确认[素材来源与许可](assets/NOTICE-来源与许可.md)的署名、来源与授权提示。

## 查看许可说明

本项目许可证尚未确定，仓库暂无 `LICENSE`。许可证名称与商用范围确定后，本节补充许可证名称、可用范围和 `LICENSE` 链接。第三方依赖的许可证文本位于 `third_party/licenses/`；`assets/presets/` 下的 5 套社区资源包自 v0.1.0dev3 起随仓库与 dev 发行包一并分发，版权归各作者所有、保留署名与来源（详见 `assets/NOTICE-来源与许可.md`）。

## 发布前核对

发布前逐项确认以下内容。

- [ ] 仓库地址、支持平台、工具链、构建与启动命令已按当前构建填写，`<...>` 占位已全部替换。
- [ ] `LICENSE` 已加入仓库，许可证名称与“查看许可说明”一节一致。
- [ ] 界面截图与主指引、专题指引、参考手册、开发者文档已补齐，并在文档地图登记。
- [ ] 图标与截图位于 `doc/img/`，截图不含个人信息。
- [x] 5 套社区资源包（`assets/presets/`）已随仓库与发行包分发；来源、署名与授权提示记录在 `assets/NOTICE-来源与许可.md` 与 `presets.json`（维护者决定，版权归原作者）。
- [ ] 源码与资源目录已落地，本文目录树已同步更新。
- [ ] 所有站内链接可点，本页与文档地图的适用版本一致。
- [ ] `ctest --test-dir build --output-on-failure` 全部通过；`--autoplay-run` 报告 AP / 1,000,000；截图与日志已归档。
- [ ] U 盘工作目录备份已按[备份与恢复](doc/dev/backup.md)执行并校验。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版，按 README 模板与文档格式规范起草 | — |
| 2026-12-16 | v0.1.0-dev | 填入当前可运行构建：读谱/游玩、Fluent 3 UI、社区谱面/资源包、截图与构建命令 | lead |
| 2026-12-18 | v0.1.0dev3 | 修复批次：Hold 判定/暂停、贴图与渲染、音频状态与解码、资源包/曲库安全、构建脚本；版本号改为 `0.1.0dev3`；详见 `CHANGELOG.md` | lead |

## 相关文档

- [文档地图](doc/README.md)
- [主指引](doc/guide.md)
- [谱面格式参考](doc/reference/chart-format.md)
- [架构概览](doc/dev/architecture.md)
- [素材来源与许可](assets/NOTICE-来源与许可.md)
