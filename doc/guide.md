# RasterBeat 主指引

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `src/main.cpp`、`src/app/`

本文带你在本机完成“构建并启动 RasterBeat → 在 Phigros 风格选歌页选曲 → 读一张谱 → 真正玩一局 → 导入社区谱面 → 在线搜谱 / 本地 RKS / 好友与联机 → 调设置与资源包 → 用命令行截图”的完整流程；选歌页的逐项交互与成绩规则见[选歌界面指引](./guides/song-select-guide.md)，Manager 搜谱、本地 RKS、好友/局域网联机与同机双打见[社区与联机指南](./guides/community-guide.md)，谱面字段与模块内部见[谱面格式参考](./reference/chart-format.md)与[架构概览](./dev/architecture.md)。

## 前置条件

- Windows 10 19044 及以上或 Windows 11（当前验证环境为 Windows 10 19044 虚拟机）。
- MinGW-w64 g++ 16.2、CMake 3.24+、Ninja 在 `PATH` 中；也可换用兼容的 C++20 工具链并调整 `SDL3_DIR`。
- 仓库已带 SDL3 3.4.22、miniaudio、stb、nlohmann/json、miniz，无需联网拉依赖。
- 系统或本机目录中有可用的 OpenGL 3.3 Core 驱动。只有 GDI Generic 1.1 的虚拟机请先看“常见问题”的 Mesa 条目。

## 构建并启动

在仓库根目录执行。首次配置会写入 `build/`，之后只增量构建。

```powershell
cmake --preset default
cmake --build --preset default
ctest --test-dir build --output-on-failure
.\build\rasterbeat.exe
```

成功标志：测试全部通过（CTest 10 组）；随后出现 **Phigros 风格选歌页**：全屏黑色斜切布局，左侧曲目列表（本地/备份默认选中《人是猫》，公开克隆与发布包默认选中《Glass Current》），右侧大曲绘与实际难度定数，底部 7 位分数与 `NEW`，右下“开始”按钮。

> [!WARNING]
>
> 直接双击 `rasterbeat.exe` 前请确认 `build/SDL3.dll`、`build/assets/` 与 `build/resources/` 与 exe 位于同一目录（构建后会自动复制）。只复制 exe 会启动失败。

不想解压或没有工具链时，直接下载 GitHub Releases 的 **`RasterBeat-v0.2.0dev1-portable.exe`**：单文件纯 exe（约 39 MB），把 exe、`SDL3.dll`、`assets/`、`resources/` 与许可证全部内嵌，放到任意目录或 U 盘双击即可游玩；首次运行解压到 `%LOCALAPPDATA%\RasterBeat\portable\v0.2.0dev1-<哈希>\` 后复用（缓存损坏会自动重解压），不安装、不写注册表，命令行参数（如 `--page`、`--screenshot`、`--version`）原样透传。绿色压缩包 `RasterBeat-v0.2.0dev1-win64.zip` 同样可用，解压后保留同目录的 `SDL3.dll`、`assets/`、`resources/` 即可。

首次启动不写入仓库：设置、用户曲库、成绩与用户资源包位于 `%APPDATA%\CookieTZH\RasterBeat\`（`settings.json`、`charts/`、`records.json`、`respacks/`）。内置演示曲从 `build/assets/charts/` 只读加载；本地/备份含 6 首 Phira 社区演示曲、官方《Chronologika》IN/HD 验证谱（均仅本地，不进公开仓库/发布包）与 3 首原创演示曲（本地共 11 个条目）；公开克隆与发布包只有 3 首原创。窗口首次打开时应看到选歌页：

<p align="center">
  <img src="./img/app/app-10-songselect-1440x780.png" alt="Phigros 风格选歌页：左侧黑色斜带列出六首社区演示曲，人是猫选中；右侧大曲绘、实际难度图标与光束、曲绘署名、小头像；底部实际难度格、分数与 NEW、开始按钮" width="92%">
</p>

## 选歌页：默认入口

选歌页是独立的全屏界面（不带 Fluent 侧栏），与 Fluent 谱面库/设置/关于/游玩是两套视觉；完整交互、排序、成绩与预览规则见[选歌界面指引](./guides/song-select-guide.md)。

1. 启动后点击左侧任意一行选曲：曲绘、模糊背景、署名、实际难度与分数一起更新，并自动播放 15 秒循环预览。
2. 右侧图标和底部难度格显示当前谱面的实际难度。若同一曲目有多个独立谱面（如《Chronologika》IN 和 HD），在左侧选对应条目。
3. 点击左上“排序方式”循环 默认 / 难度 / 名称；点击右上玩家条或右下圆形小头像折叠/展开名称。
4. 点击右下 **开始**：预览停止 → 2s 斜切黑幕 → 进入游玩；从选歌进入时，暂停/结算的返回按钮为“返回选歌”，返回后保留曲目/难度并显示本次成绩。
5. 点击左上返回箭头进入 **Fluent 谱面库**；“设置”进入 Fluent 设置页；从侧栏“选歌”可随时回到选歌页。

> [!NOTE]
>
> 一个条目对应一张可玩谱面，只显示该谱面的实际难度。未游玩显示 `0000000` / `00.00%` / `NEW`；自动演示不写成绩。

## 浏览谱面库，在选歌页开始游玩

**Fluent 谱面库** 页（选歌页返回箭头或侧栏“谱面库”）只负责浏览、管理与导入：左侧卡片网格展示当前曲库；点击任意卡片在右侧看封面、曲师、谱师、画师、等级、物量/判定点、时长与格式，以及“开始游玩请前往「选歌」页”的提示。谱面库不提供游玩入口，选中卡片或导入完成都不会跳转页面或自动开始游玩。本地/备份曲库有 11 个条目（6 首 Phira 社区曲 + 官方《Chronologika》IN/HD + 3 首原创），公开克隆与发布包为 3 首原创 + 你的导入曲。

<p align="center">
  <img src="./img/app/app-01-library-dark.png" alt="Fluent 3 谱面库（本地 11 个条目：6 首 Phira 社区曲 + 官方《Chronologika》IN/HD + 3 首原创）：左侧导航含选歌/谱面库/设置/关于，中间卡片网格与滚动，右侧选中谱面详情与前往选歌页的提示" width="70%">
</p>

1. 切换到 **选歌** 页（点击左侧导航“选歌”；启动时默认就在选歌页），选一张谱（例如 **Neon Raster** 或社区曲 **人是猫**），确认右下 **开始** 可用。
2. 点击 **开始**（或按 `Enter`）后进入 16:9 舞台：左上暂停、顶部居中连击、右上 7 位分数、顶部进度条、中央动态判定线与音符。
3. 用键盘或鼠标/触摸击打音符；音符到达判定线时按对应时机按下。

成功标志：连击与分数随击打增长；漏掉音符时连击清零并出现 Miss；进度条随时间推进。

<p align="center">
  <img src="./img/app/app-06-game-dark.png" alt="游玩界面：模糊封面背景、两条动态判定线、蓝色 Tap 音符、金色与灰色命中圆环，顶部显示连击 54 与分数 0360000，左上暂停与自动演示标识" width="70%">
</p>

### 操作与判定

| 操作 | 按键 / 动作 | 说明 |
| :--- | :--- | :--- |
| 击打 Tap / Flick / Hold 头 | `D` `F` `J` `K` `Space` | 任意键匹配时间窗内最近的未判定音符；同时多押需要多个键/指针 |
| 指针击打 | 鼠标左键、触摸 | 以指针在舞台内的横向位置参与匹配；时间距离优先，时间相同再选横向最近 |
| 按住 Hold | 保持按键/指针不松开 | 头判 Perfect/Good 后保持到长按结束，尾判 Perfect 并再计 1 个判定点 |
| 暂停 / 继续 | `Esc`，或左上暂停按钮 | 暂停时音频时钟冻结、输入槽清空 |
| 自动演示 | **设置 → 游玩 → 自动演示** | 所有音符自动 Perfect，仍显示 HUD 与结算，适合读谱与展示 |
| 指针拖拽 | 按住不放 | 松手才结束；拖出控件不会误取消已开始的滑块/滚动 |

判定窗口：Perfect ±80 ms、Good ±160 ms、Bad ±180 ms；超过 180 ms 未命中判 Miss；早于 −180 ms 的输入忽略。Drag 自动 Perfect。Hold 计 2 个判定点，其余各 1 个。分数与准确率公式见[架构概览的判定与计分](./dev/architecture.md#判定与计分)。

> [!TIP]
>
> 想只看谱面而不想被 Miss 打断：在设置里打开 **自动演示**，再开始游玩。自动演示同样走完整判定与结算，可直接验证谱面音画对齐。

### 暂停与结算

- 局中按 `Esc` 或点左上暂停：背景保留当前画面并压暗，弹出 **已暂停** 卡片；可 **继续游玩**、**重新开始**、**返回谱面库**。
- 全曲结束并完成判定后弹出结算：显示 **ALL PERFECT / FULL COMBO / CLEAR** 标签、7 位分数、准确率、最大连击与 Perfect/Good/Bad/Miss 数量；可 **再来一次** 或 **返回谱面库**。
- 结算触发条件为判定全部完成且歌曲时间到达“音频时长与内容结束的较大值 + 尾音”；暂停期间不会触发。

<p align="center">
  <img src="./img/app/app-08-result-dark.png" alt="结算界面：ALL PERFECT 标签、分数 1000000、准确率 100.00%、最大连击 150，以及 Perfect 150、Good 0、Bad 0、Miss 0 四格统计" width="70%">
</p>

## 导入社区谱面

谱面库右上角提供两种导入方式，也可以把文件或文件夹直接拖进窗口。

1. 导入 `.pez` / `.zip`：点 **导入 .pez**，选择包文件；或把文件拖入窗口。
2. 导入文件夹：点 **导入文件夹**，选择包含 `chart.json` 的谱面文件夹；或把文件夹拖入窗口。
3. 导入成功：右下角出现“已导入 …”Toast，曲库多出一张卡片并自动选中高亮，方便你定位和查看新谱面；自动选中只是定位，不会切换页面，也不会自动开始游玩。导入失败：出现错误 Toast，原曲库不变。

支持来源与字段见[谱面格式参考](./reference/chart-format.md)。当前构建**不支持** Kipphi KPA 与 PEC `.pec`；遇到时会给出明确错误，不会崩溃。无音频或音频损坏的谱面仍会导入并显示，但谱面库详情会提示缺少文件、无法游玩；在选歌页按 **开始** 时会拒绝进入并说明原因（缺少谱面时该条目无法选中开始）。

> [!WARNING]
>
> 导入会复制文件到用户曲库 `%APPDATA%\CookieTZH\RasterBeat\charts\`，不修改原包；同名导入会自动生成唯一目录名，不会覆盖已有谱面。请只导入你信任来源的谱面与资源包。

## 搜谱、本地 RKS、好友与联机

v0.2.0dev1 在侧栏新增三个页面，完整操作、规则与边界见[社区与联机指南](./guides/community-guide.md)：

| 页面 | 一句话 | 入口 |
| :--- | :--- | :--- |
| **Manager · 搜谱** | 在 Phira / Phigros 来源在线搜索，Phira 结果可 **获取并导入** `.pez` 后 **定位到选歌页** | 侧栏 **Manager · 搜谱** |
| **连接 · RKS** | 本地估算 RKS（起始值 + 27 常规 + 3 完美槽位，手打 ≥ 70% 才计入，自动演示不计）；可选 TapTap 扫码只确认身份 | 侧栏 **连接 · RKS** |
| **好友与社团** | 当前谱面、同机双打（P1 `A S D F` / P2 `J K L ;`）、局域网房间（六位房间码）、好友备注与 IPv4 | 侧栏 **好友与社团** |

- 低于建议配置（8 GB / 4 线程）时，**设置 → 游玩** 先出现 **已了解后果**，确认后才能开启 **多人对战**；好友页在关闭时显示原因与 **前往设置**。
- 用户数据文件：`settings.json`（含 `multiplayer` / `lowSpecAccepted` / 好友 `club`）、`local-rks.json`、`records.json`、`downloads/`、`charts/`、`respacks/`，均在 `%APPDATA%\CookieTZH\RasterBeat\`（或 `--user-dir` 指定的目录）。

## 调设置与换肤

侧栏 **设置** 页包含以下分组，修改会立即生效并保存到 `settings.json`；右上 **重置默认** 可恢复默认值。

| 分组 | 项 | 说明 |
| :--- | :--- | :--- |
| 游玩 | 自动演示 | 进入游玩时全自动 Perfect |
| 音频 | 音频偏移 | −200..+200 ms；正值让谱面相对音频延后，用于补偿声画延迟 |
| 音频 | 音乐音量 | 0–100%，实时作用于音频回调输出 |
| 外观 | 主题 | 深色 / 浅色；同时更新窗口深色标题栏与界面颜色 |
| 外观 | 减少动效 | 关闭页面/控件过渡，状态变化瞬到稳态 |
| 谱面库 | 曲库路径 | 显示用户曲库位置；**打开文件夹**、**重新扫描** |
| 资源包 | 内置 / 社区资源包 | 选择音符贴图与打击特效皮肤；默认“内置（Fluent 绘制）”；找不到所选包时回退内置 |

<p align="center">
  <img src="./img/app/app-03-settings-dark.png" alt="设置页：左侧游玩与音频卡片（自动演示、音频偏移、音乐音量），右侧外观与谱面库卡片，以及资源包选择区" width="70%">
</p>

> [!NOTE]
>
> 截图使用隔离的 `--user-dir build\screenshot_user`，因此“曲库路径”显示为 `build\screenshot_user\charts`，避免暴露个人目录；正常运行时该路径是 `%APPDATA%\CookieTZH\RasterBeat\charts`。截图中的资源包来自 `assets/presets/`（5 套社区预设，自 v0.1.0dev3 起随仓库与发行包分发）。

**资源包** 是可选皮肤：内置绘制始终可用；资源包只改变音符/打击特效等皮肤表现，不改变判定、时钟与计分。5 套社区预设（`assets/presets/`）自 v0.1.0dev3 起随仓库与发行包一并分发；也可在 `assets/presets/` 放入自己的资源包，或把包放到用户目录 `respacks/` 后重新扫描。使用、署名与再分发边界见[资源包指南](./guides/resource-pack-guide.md)与[素材来源与许可](../assets/NOTICE-来源与许可.md)。

浅色主题截图见 `doc/img/app/app-02-library-light.png` 与 `doc/img/app/app-04-settings-light.png`；深色与浅色共用同一布局与控件，仅 token 不同。

## 用命令行截图与自动演示验证

除交互模式外，`rasterbeat.exe` 支持无人工点击的验证模式；日志默认写到 `<exe 目录>/rasterbeat.log`，也可用 `--log <file>` 指定。以下命令均在仓库根目录执行。

```powershell
# 选歌页 1440×780（默认首曲/EZ/NEW；本地为社区曲《人是猫》）
.\build\rasterbeat.exe --page select --width 1440 --height 780 --user-dir build\screenshot_user --screenshot build\screenshots\app-10-songselect-1440x780.png

# 指定曲目/难度；--demo-records 只在内存 seed 已游玩成绩
.\build\rasterbeat.exe --page select --width 1440 --height 780 --song "Glass Current" --difficulty in --demo-records --user-dir build\screenshot_user --screenshot build\screenshots\app-11-songselect-in.png

# 曲库深色截图（Fluent 谱面库；本地 11 个条目）
.\build\rasterbeat.exe --page library --theme dark --screenshot build\screenshots\library.png

# 游玩第 17.1 秒的自动演示画面
.\build\rasterbeat.exe --page game --chart "Neon Raster" --at 17.1 --autoplay --screenshot build\screenshots\game.png

# 暂停 / 结算遮罩
.\build\rasterbeat.exe --page game --chart "Neon Raster" --at 17.1 --overlay pause --screenshot build\screenshots\pause.png
.\build\rasterbeat.exe --page game --chart "Neon Raster" --overlay result --screenshot build\screenshots\result.png

# 用某个资源包截一张游戏图（--pack 只影响本次运行，不写入设置）
.\build\rasterbeat.exe --page game --chart "Neon Raster" --at 17.1 --pack relics-of-stars --screenshot build\screenshots\game-pack.png

# 跑完整局自动演示并退出（校验 AP / 1,000,000 / 完成时间）
.\build\rasterbeat.exe --autoplay-run --chart "Neon Raster" --log build\autoplay.log

# 社区页面截图：Manager / 连接 / 好友（好友页需在用户目录 settings.json 开启 multiplayer 才显示 LAN 卡片）
.\build\rasterbeat.exe --page manager --theme dark --user-dir build\screenshot_user --screenshot build\screenshots\manager.png
.\build\rasterbeat.exe --page connect --theme dark --user-dir build\screenshot_user --screenshot build\screenshots\connect.png
.\build\rasterbeat.exe --page friends --theme dark --user-dir build\screenshot_user --screenshot build\screenshots\friends.png

# 同机双打自动验证（输出 [duo] PASS；p1.png / p2.png 写到用户目录）
.\build\rasterbeat.exe --local-duo-test --song "Neon Raster" --user-dir build\screenshot_duo
```

成功标志：截图模式输出 `[screenshot] OK frames=...` 且 PNG 生成；`--autoplay-run` 输出 AP 通过并以退出码 0 结束；`--local-duo-test` 输出 `[duo] PASS`。命令参数与默认值以 `--help` 为准；无音频设备时，截图模式仍按 `--at` 的确定性帧渲染，但 `--autoplay-run` 需要设备时钟。`scripts/capture_screenshots.ps1` 会一次生成 `app-01..19` 全部截图（含同机双打两张）。

> [!NOTE]
>
> 截图模式使用虚拟时间推进约 55 帧，让页面过渡、弹层入场与 Toast 稳定；音频设备可用时会把音频定位到 `--at` 后暂停，音频不可用时只渲染确定性画面。自动化截图脚本见 `scripts/capture_screenshots.ps1`。

## 做完之后检查

- [ ] `cmake --preset default`、`cmake --build --preset default`、`ctest --test-dir build --output-on-failure` 均成功。
- [ ] 启动后默认看到 Phigros 风格选歌页：本地 11 个条目（6 首 Phira 社区曲 + 官方《Chronologika》IN/HD + 3 首原创；首曲《人是猫》选中、EZ、`0000000` / `00.00%` / `NEW`），公开 clone 与发布包为 3 首原创；切换行/难度/排序时联动正确。
- [ ] 选歌页的返回箭头回 Fluent 谱面库、设置进 Fluent 设置页、侧栏“选歌”回选歌页；从选歌页开始游玩后暂停/结算按钮为“返回选歌”，返回后保留曲目/难度并显示成绩。
- [ ] 进入 **Neon Raster** 或社区曲 **人是猫** 能完整游玩/自动演示到结算；`--autoplay-run --chart "Neon Raster"` 报告 AP / 1,000,000。
- [ ] 暂停、继续、重新开始、返回曲库/选歌都可用；暂停期间音频与进度冻结；自动演示不写选歌成绩。
- [ ] 能导入一个 `.pez` 或谱面文件夹；坏包/坏 JSON 被拒绝且原曲库不变；导入成功后只出现 Toast 并在谱面库高亮定位新卡片，不跳转页面、不自动开始游玩；谱面库详情没有“开始游玩”按钮，在谱面库按 `Enter` 也不会启动游玩。
- [ ] 设置修改会在重启后保留；深浅主题与减少动效生效。
- [ ] 资源包列表能看到本地预设；选中后游戏内音符/特效使用对应皮肤，取消后回退内置绘制。
- [ ] **Manager · 搜谱** 能按关键词搜索并显示来源/详情；Phira 结果可 **获取并导入**（`.pez` 落到 `downloads/` 并进入曲库），成功后能 **定位到选歌页**；失败提示不覆盖已有谱面；断网时给出可读失败提示。
- [ ] **连接 · RKS** 起始值可保存并在重启后保留；手打 ≥ 70% 的成绩计入本地提升，自动演示不计；TapTap 未配置时显示“TapTap 未连接 · RKS 为本地估算”。
- [ ] 低配时 **设置 → 游玩** 需先勾选 **已了解后果** 才能开 **多人对战**；好友页关闭时显示“多人对战已关闭”与 **前往设置**。
- [ ] **好友与社团** 能保存/移除好友；**同机双打 · 打开第二窗口** 打开两个独立窗口，`--local-duo-test` 输出 `[duo] PASS`；局域网房间可创建/加入（同曲同音频、六位房间码），断线或切出退出对战。
- [ ] 截图与日志生成成功；README 中的截图与实际界面一致（`app-10..15` 为选歌页，`app-16..18` 为社区页面，`app-19` 为同机双打）。

## 常见问题

**启动时报“OpenGL 3.3 is required / GDI Generic 1.1”**

当前虚拟机只有 GDI Generic 1.1，需要软件 OpenGL。把 Mesa llvmpipe 的 `opengl32.dll`、`libgallium_wgl.dll`、`libLLVM-23.dll` 等同目录 DLL 放到 `rasterbeat.exe` 旁（开发环境在 `build_tools/mesa/x64/`，最终备份的 `build/` 已带）；程序会自动设置 `GALLIUM_DRIVER=llvmpipe`。不要在没有 Mesa 的机器上只复制 `opengl32.dll` 一个文件。

**启动后看到的是选歌页，不是 Fluent 谱面库**

当前默认启动页是 Phigros 风格选歌页（独立全屏、无侧栏）。点左上返回箭头进入 Fluent 谱面库；“设置”进入 Fluent 设置页；从 Fluent 侧栏点“选歌”可回到选歌页。`--page library` 可直接以 Fluent 谱面库启动。

**选歌列表只有 3 首，没有《人是猫》等社区曲**

公开 Git 仓库不包含 6 首 Phira 社区演示曲与官方《Chronologika》验证谱（未获再分发许可，仅本地/U 盘备份保留）；5 套社区资源包自 v0.1.0dev3 起随仓库与发行包分发；发布包与公开仓库一致，不含社区曲/官方验证谱（仅 3 首原创）。本地/备份应看到 11 个条目（6 首 Phira 社区曲 + 《Chronologika》IN/HD + 3 首原创）；若本地也缺社区曲，确认 `assets/charts/community-*` 是否存在且 `build/assets/charts/` 已同步复制（重新构建或手动复制）。公开 clone 可自行导入 `.pez`/文件夹补充曲目。

**选了 EZ，但进游戏后觉得像 IN 难度**

当前每个条目只展示一张谱面的实际难度，战绩按条目与难度记录。没有其他难度格不代表加载失败，详见[选歌界面指引](./guides/song-select-guide.md)。

**选歌页成绩没保存 / 为什么截图里有分数**

真实手玩完成结算后才会写入 `records.json`（`%APPDATA%\CookieTZH\RasterBeat\records.json`，`--user-dir` 时为该目录）；**自动演示不写成绩**。截图/验收里的 0987654、1000000 等由 `--demo-records` 只在内存 seed，不写盘、不覆盖真实成绩。手动删除 `records.json` 可重置为全部 `NEW`。

**选歌页没有预览声音**

先确认系统输出设备与“设置 → 音频 → 音乐音量”；预览跟随该音量。`--screenshot` 与自动化默认禁用预览；音频设备不可用时选歌页仍可操作，只是静默。预览为 15 秒循环、前后 1 秒淡入淡出，切歌/开始/设置/离开会停止或重载。

**启动后提示音频设备不可用（游玩）**

`AudioEngine::init()` 打不开默认播放设备时会给出错误提示并阻止游玩，读谱与设置仍可使用；选歌页预览会静默降级。请检查系统输出设备；远程桌面/无声卡环境可先解决设备问题，不要用“假时钟”继续游玩。截图模式在无音频设备时仍可渲染确定性画面。

**导入 `.pez` 提示“路径穿越”或拒绝**

导入器会拒绝包含绝对路径、盘符、`..`、空名或控制字符的压缩包，并限制单文件 256 MiB / 总量 1 GiB / 4096 条目。请用可信来源重新打包，不要修改安全限制绕过。

**导入的谱面没有声音，或开始游玩时被拒绝**

曲库没有找到音频，或音频无法被 OGG/MP3/WAV/FLAC 解码。此时曲库仍会列出谱面，谱面库详情会提示“缺少谱面文件/缺少音频文件，无法开始游玩”等原因；在选歌页按 **开始** 时会弹出提示并留在选歌页，不会进入游玩。补齐可解码的音频文件后重新导入即可。

**一个文件夹里有多个难度谱面，只导入了其中一首**

当前一个文件夹/一个 `.pez` 对应一首谱，优先 `info` 的 `Chart` 提示或 `chart.json`。请把不同难度拆成独立目录后分别导入。

**资源包列表是空的**

把 Phira 格式资源包放到 `%APPDATA%\CookieTZH\RasterBeat\respacks\`（或 `assets/presets/`）后点 **重新扫描**。5 套社区预设随仓库/发行包分发；公开仓库不含社区演示曲。包格式与授权见[资源包指南](./guides/resource-pack-guide.md)。

**截图命令卡住不退出**

Mesa llvmpipe 下 `SDL_DestroyWindow` 会挂起，应用使用 `shutdown → flush → std::_Exit` 快速退出；请确认 exe 与 Mesa DLL 同目录，并查看 `build/rasterbeat.log` 或 `--log` 指定的日志。`--screenshot` 的 PNG 必须位于可写目录。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；构建、曲库、游玩、导入、设置、资源包与截图验证 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 默认入口改为 Phigros 选歌页；补选歌流程、9 首本地曲库/3 首公开 clone、成绩与预览、社区曲与截图 FAQ | lead |
| 2026-12-18 | v0.1.0dev3 | 合并选歌页文档；同步修复批次与资源包分发口径（5 套预设随仓库/发行包，社区曲仍本地-only） | lead |
| 2026-12-19 | v0.2.0dev1 | 新增搜谱、本地 RKS / TapTap 连接、好友与社团、局域网联机、同机双打、低配门槛；`ctest` 扩至 10 组；补社区页面截图与检查项；Release 增单文件便携版 `RasterBeat-v0.2.0dev1-portable.exe` | lead |

## 相关文档

- [社区与联机指南](./guides/community-guide.md)
- [选歌界面指引](./guides/song-select-guide.md)
- [Phigros 风格选歌界面规格](./reference/phigros-web-ui-spec.md)
- [谱面格式参考](./reference/chart-format.md)
- [资源包指南](./guides/resource-pack-guide.md)
- [架构概览](./dev/architecture.md)
- [音频时钟决策记录](./adr/0001-audio-clock-source.md)
- [素材来源与许可](../assets/NOTICE-来源与许可.md)
