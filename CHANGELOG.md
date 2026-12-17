# 更新记录

> [!NOTE]
>
> 版本号遵循 `<主>.<次>.<修订>`；预发布用 `-dev.N`。只追加，不改写历史条目。

## v0.1.0-dev.2 — 2026-12-17

### 新增

- **Phigros 风格选歌页（默认启动）**：全屏 `skewX(-15°)` 斜切布局、全屏模糊曲绘背景、左侧可滚动曲目列表、右侧大曲绘（内容正放裁切）、四难度线性图标 + 选中光束、曲绘署名、圆形小头像、底部四难度格 + 7 位分数 + 准确率 + `NEW`、开始按钮、玩家条折叠/展开；点击/滚轮/`Esc`；2s 斜切黑幕转场后进入游玩。
- **选歌联动与数据**：四难度 EZ/HD/IN/AT（显式 `EZRanking/HDRanking/INRanking/ATRanking` 或从 `Level` 回退）、排序 默认/难度/名称、选曲/难度/成绩/预览同步；成绩按曲目+难度持久化到 `records.json`，手玩结算写入、自动演示不写；`--demo-records` 仅内存种子。
- **15 秒预览音频**：从 `SliceAudioStart` 起循环，1s 淡出/淡入，切歌重载、切难度不重启、离开/设置/开始停止；跟随设置音量；设备不可用静默降级。
- **渲染器斜切/多边形原语**：`Parallelogram`、`fillParallelogram/fillSkewedRect`、`drawParallelogramImage/drawSkewedImage`（图片正放、斜形裁切）、`fillTriangle/fillConvexPolygon` 与渐变版本；`render_smoke --skew-demo` 40 项像素断言。
- **6 首 Phira 社区演示曲（本地/U 盘备份，不进入公开仓库）**：《人是猫》《little explorer》《City of Ashes》《Babaroque (Original Mix)》《GOODWORLD》《Chronostasis 2021》，落在 `assets/charts/community-01..06-*`，每首附 `SOURCE.md`、保留 `info.yml`、补齐定数/预览起点/署名；旧 3 首原创保留为公开 clone 回退（本地共 9 首）。
- **CLI / 测试**：`--page select|phigros`、`--song`、`--difficulty ez|hd|in|at`、`--sort default|difficulty|name`、`--demo-records`；新增 `phigros_select_smoke`（296 checks + 14 张截图）；`render_smoke --skew-demo`。
- 选歌页 1440×780 / 1280×800 / 1920×1080 响应式与 6 张实拍截图；旧 Fluent 页面截图按 9 首曲库重拍。

### 变更

- **默认启动页由 Fluent 谱面库改为 Phigros 选歌页**；左上返回箭头回 Fluent 谱面库，设置进 Fluent 设置页；Fluent 侧栏新增“选歌”入口；从选歌页开始游玩后，暂停/结算返回“返回选歌”并保持选中曲目/难度与本次成绩，从曲库卡片进入仍返回曲库。
- 曲库本地 9 首（6 社区 + 3 原创）、公开 clone 3 首原创 + 用户导入；`integration_tests` 改为动态条目断言（本地 9 首 14508 assertions；社区曲只验证可加载，不跑长 autoplay）。
- 旧 3 首 `info.txt` 增定数、`SliceAudioStart: 8.0`、`Illustrator: RasterBeat Visual Lab`；`chart.json` 仅 illustrator 字段同步；音频/封面/音符零变化；`--only charts` 幂等。
- 演示曲库不再新增原创合成曲（原计划的 Afterimage / Lumen Drift / Paper Satellites 未落盘）；改为社区现成谱面，按用户要求保留 `assets/charts/community-*` 本地-only。

### 修复

- **带大 ID3v2 标签的 MP3 时长探测**：`probeMp3` 先跳过 ID3 标签再探测首帧，修复 `City of Ashes`（146.18s）与 `Babaroque`（149.19s）回退为 `contentEnd`、`audioDurationKnown=false` 的问题。
- **斜切曲绘内容正放**：新增斜形 mask 裁切而非对图片做剪切，避免曲绘/头像内容倾斜；亮色封面上图标、光束与署名不可读的问题通过深色衬底、更强光束与柔和投影修复。
- 资源包/选歌页在无音频、缺图、空曲库、损坏 `records.json`、CJK 玩家名等场景不崩溃、不白屏。

### 文档

- 新增[选歌界面指引](doc/guides/song-select-guide.md)与[Phigros 风格选歌界面规格](doc/reference/phigros-web-ui-spec.md)（含 RasterBeat 实现说明/偏差/验收）。
- 更新 [README](README.md)、[主指引](doc/guide.md)、[架构概览](doc/dev/architecture.md)、[文档地图](doc/README.md)、[素材来源与许可](assets/NOTICE-来源与许可.md)、[备份与恢复](doc/dev/backup.md)、[谱面格式参考](doc/reference/chart-format.md)；文档版本升至 `v0.1.0-dev.2`。
- 新增选歌页 6 张实拍图与旧 Fluent 页面 9 张重拍图（`doc/img/app/app-01..15`）。

### 破坏性变更

| 旧用法 | 现行为 | 迁移方式 |
| :--- | :--- | :--- |
| 启动直接进入 Fluent 谱面库 | 默认进入 Phigros 选歌页 | 点左上返回箭头或侧栏“谱面库”；`--page library` 仍可直接进 Fluent 谱面库 |
| 本地曲库固定 3 首演示曲 | 本地 9 首（6 社区 + 3 原创）；公开 clone 3 首原创 | 无需迁移；社区目录可整体删除；`integration_tests` 已动态断言 |
| `tests` 6 组 | 7 组（新增 `phigros_select_smoke`） | 无需迁移；`ctest` 全部运行 |

### 已知限制

- 一个曲目条目只有一张可玩谱面，EZ/HD/IN/AT 共用；成绩按难度分别记录；四难度独立谱面映射未实现。
- 社区演示曲未获再分发许可，仅本地/备份；公开仓库不含音频/曲绘/谱面；README 截图含本地社区曲画面，仅作演示记录。
- 选歌页触摸滑动未实现（鼠标点击/滚轮可用）；无开始点击音效；玩家名固定 `CookieTZH`、rks 固定 `NULL`；无个人资料/在线排行。
- 未引入原站图标/字体/头像：图标/光束自绘、头像项目图标、系统字体；与规格的偏差见规格实现说明。
- `little-explorer` 谱面 35MB/81 线，扫描约 1–3s；《人是猫》contentEnd 距音频尾约 0.59s（社区原谱如此）。
- 仍仅验证 Mesa llvmpipe；真实 GPU/非 100% DPI/多显示器未实测；Phira 全站 UI 与 `src/phi` 仍是下一阶段。

---

## v0.1.0-dev — 2026-12-16

### 新增

- 可游玩的 Windows 原生 Phigros 读谱器：曲库、导入、游玩、暂停、重开、结算与自动演示。
- 官方 Phigros v3 / v1 与 RPE / `.pez` 谱面读取；曲库扫描、文件夹与 `.pez` / `.zip` 导入、元数据合并、安全解压与错误隔离。
- 音频主时钟：SDL3 音频回调按已消费帧推导歌曲时间；支持 OGG Vorbis、MP3、WAV、FLAC 解码，音频缺失或损坏时静音回退，设备缺失时拒绝进入游玩。
- 确定性判定：±80 / ±160 / ±180 ms 窗口、四类音符、Hold 头尾双判定、Drag 自动、指针和弦、AP / FC / CLEAR 与 7 位分数。
- Fluent 3 界面：深色 / 浅色主题、曲库 / 设置 / 关于 / 游玩四页、圆角/阴影/模糊封面、Windows 11 官方缓动与时长、减少动效。
- 社区资源包（Phira / prpr 格式）：本地 5 套开发预设、设置页切换、Tap/Drag/Flick 贴图与 Perfect/Good 命中特效替换、`--pack` 覆盖与缺失回退；Hold 与打击音暂保持内置。
- 原创演示内容：Glass Current、Neon Raster、Signal Horizon 三首合成曲目、三张程序化封面与三份官方 v3 谱面。
- 验证与交付工具：CTest 六组测试、`--screenshot` 截图、`--autoplay-run` 整局自动演示、`scripts/capture_screenshots.ps1` 与 U 盘备份脚本。

### 变更

- 由早期“空仓库 + 文档模板”快照更新为可构建、可运行的 v0.1.0-dev 构建；README、文档地图与截图同步更新。
- 曲库时长语义：`Chart::contentEnd` 为可玩音符内容结束时间；无音频/坏音频条目的曲库时长回退为 `contentEnd`，有音频时为音频时长。

### 修复

- OGG Vorbis 解码：miniaudio 需要 stb_vorbis 头；按 `STB_VORBIS_HEADER_ONLY` 配方接入 `third_party/stb/stb_vorbis.c` 后三首演示 OGG 正常解码。
- 资源包图标/贴图图集：Renderer 的 `ImageOptions.source` 支持归一化子矩形，命中特效序列帧可直接按 UV 取帧。
- 本机 Mesa llvmpipe：`configureMesaSoftGL()` 自动选择 llvmpipe；Mesa 下退出改用 `std::_Exit`，避免 `SDL_DestroyWindow` 挂起。

### 文档

- 新增[主指引](doc/guide.md)、[谱面格式参考](doc/reference/chart-format.md)、[资源包指南](doc/guides/resource-pack-guide.md)、[架构概览](doc/dev/architecture.md)、[备份与恢复](doc/dev/backup.md)、[音频时钟决策记录](doc/adr/0001-audio-clock-source.md)。
- 更新 [README](README.md) 与[文档地图](doc/README.md)；新增[素材来源与许可](assets/NOTICE-来源与许可.md)。
- 归档外部整理的 [Phira 界面对齐参考规格](doc/reference/phira-ui-spec.md) 与 `src/phi/` 接口契约（`rb::phi`，已通过语法检查、未接入构建）；当前构建仍为 Fluent 3，Phira 风格替换列入下一阶段路线图。

### 破坏性变更

无。早期快照没有可运行构建与公开接口。

### 已知限制

- 节点式玩法编辑器、Lua 扩展、谱面编辑器与作品打包尚未实现。
- Kipphi KPA、PEC `.pec` 不支持；RPE 多层事件、`visibleTime`、Hold 图集与资源包打击音未接入。
- 当前验证环境为 Mesa llvmpipe 软件渲染；真实 GPU、非 100% DPI 与多显示器未实测。
- 许可证尚未确定；社区资源包仅本地开发使用，不随仓库分发，发行前需逐包取得许可。

---

## 版本对照

| 版本 | 日期 | 主要变化 | 文档快照 |
| :--- | :--- | :--- | :--- |
| v0.1.0-dev.2 | 2026-12-17 | Phigros 风格选歌页（默认）、斜切渲染原语、四难度/成绩/预览、6 首 Phira 社区演示曲（本地-only） | — |
| v0.1.0-dev | 2026-12-16 | 首个可运行开发快照：读谱、游玩、Fluent 3 UI、社区谱面/资源包 | — |
