# 更新记录

> [!NOTE]
>
> 版本号遵循 `<主>.<次>.<修订>`；预发布在修订号后追加 `dev.N`（如 `0.1.0dev3`）；历史条目保留 `v0.1.0-dev` / `v0.1.0-dev.2` 原写法。只追加，不改写历史条目。

## v0.2.0dev1 — 2026-12-19

### 新增

- **Manager · 搜谱：** 新增社区谱面搜索页，可在 **Phira** 与 **Phigros** 两个来源间切换，输入关键词搜索；结果支持 **详情**（用系统浏览器打开来源页）与 **获取并导入**（下载 `.pez` 到用户目录 `downloads/` 后导入曲库，成功后可在页面一键 **定位到选歌页**）；本地曲库条目提供“搜相关谱面”；搜索/下载/导入失败给出可读提示，不覆盖已有谱面。搜索与下载在后台线程执行（同一时间仅一个任务），不阻塞页面绘制；结果与状态只在内存中。
- **连接 · 本地 RKS：** 新增本地 RKS 估算：起始值 + 27 个常规槽位 + 3 个完美槽位，手打成绩达到 70% 准确率后才参与估算，只计入超过起始值的部分；自动演示不计；数据保存到 `%APPDATA%\CookieTZH\RasterBeat\local-rks.json`，不读取也不改写 TapTap 游戏存档。**TapTap 连接** 仅用于身份确认（二维码，`RASTERBEAT_TAPTAP_CLIENT_ID` 或内置配置；无凭据时显示“TapTap 未连接 · RKS 为本地估算”），不上传成绩、不保存授权凭证、不同步云端 RKS。
- **好友与社团：** 新增好友列表（备注 + 局域网 IPv4，保存在 `settings.json` 的 `club` 字段），支持一键填入房主地址、移除；当前谱面卡片可 **更换曲目** 或 **单人游玩**。
- **局域网联机：** 房主创建/加入房间（同曲同音频、六位房间码、仅私有 IPv4 地址），进行倒计时、实时分数/连击/进度同步与结算；断线、暂停或切出会退出对战但保留单人游玩。`src/community/Room.*` 为协议与状态机，`room_tests` 覆盖匹配、房间码、地址校验与进度同步。
- **同机双打（双窗口）：** 从好友页 **同机双打 · 打开第二窗口** 进入，P1 使用 `A` `S` `D` `F`，P2 使用 `J` `K` `L` `;`；3 秒倒计时、共享音频主时钟、各自 HUD 与实时对手分数/连击、暂停/重试/退出与结算。`--local-duo-test` 在不需人工操作的情况下跑通整局并输出 `[duo]` 结果。
- **低于建议配置的门槛：** 以 `SDL_GetSystemRAM() < 7680 MiB` 或逻辑核数 `< 4` 判定低配；低配时默认关闭多人对战，需在 **设置 → 游玩** 勾选 **已了解后果** 后才能开启 **多人对战**，否则提示“请先确认「已了解后果」”；取消“已了解后果”会同步关闭多人对战。好友页在关闭时显示说明与“前往设置”。
- **设置与 CLI：** 设置页新增“多人对战”“已了解后果”；`--page manager|connect|friends` 可直接打开新页面截图/验证。
- **测试：** 新增 `room_tests`、`profile_tests`、`search_tests`，`ctest` 现为 **10 组**；`--local-duo-test` 自动验证同机双打。`search_tests` 全部为离线确定性用例（解析、URL 校验、重定向、临时文件与安全写入），不发真实网络请求。测试临时目录优先使用 `RB_*_TEST_TMP`，其次系统临时目录，再回退到当前目录，避免受限环境写临时目录失败。
- **单文件便携版：** GitHub Release 另提供 `RasterBeat-v0.2.0dev1-portable.exe`（约 39 MB），内嵌 `rasterbeat.exe`、`SDL3.dll`、`assets/`、`resources/` 与许可证，放到任意目录或 U 盘双击即可运行；首次启动解压到 `%LOCALAPPDATA%\RasterBeat\portable\v0.2.0dev1-<哈希>\` 后复用（缓存损坏自动重解压），不安装、不写注册表，命令行参数原样透传；由 `scripts\build_portable.ps1` 与 `scripts\portable_launcher\` 构建。
- **文档：** 新增[社区与联机指南](doc/guides/community-guide.md)；README、主指引、架构概览、文档地图与截图同步更新。

### 并入 v0.1.0dev4 批次

- 鼠标和触摸输入按舞台上的音符位置与时间窗判定，共用渲染几何；键盘判定规则不变。
- 移除玩家音符流速设置；Hold 的可见头尾由谱面速度积分和音符倍率决定。修复 RPE 隐藏判定线时普通音符也被隐藏的问题；原谱的极端、零和负速度事件仍按现有映射处理。
- 谱面库只负责浏览和导入；移除详情页和曲库 Enter 的游玩入口。
- 选歌页只展示谱面实际提供的难度，缺失难度不再派生；《Chronologika》IN 与 HD 各自是独立条目。

### 已知限制

- 局域网联机已通过 `room_tests` 与房间界面冒烟验证，**未做两台真实设备跨机联机实测**；同机双打由 `--local-duo-test` 自动验证。联机双方需使用同一谱面与同一音频文件，且音频需可正常解码播放。
- TapTap 扫码连接依赖开放平台 Client ID 与网络；未配置 Client ID 时仅显示离线本地估算，不进入扫码流程。RKS 为本地估算，不是 TapTap 官方 RKS。
- 搜谱依赖 Phira / Phigros 外部公开来源；离线或来源变更时显示失败提示，不缓存搜索结果；PEC 文本谱面不收录，下载的多为 `.pez`。
- 仍只验证 Mesa llvmpipe 软件渲染；真实 GPU、非 100% DPI 与多显示器未实测；触摸滑动未实现；RPE 多层/父子线事件、`visibleTime`、官谱零长 Hold、资源包 Hold 图集与打击音仍未处理。
- 节点式玩法编辑器、Lua 扩展、谱面编辑器与打包尚未实现；许可证未确定。


## v0.1.0dev3 — 2026-12-18

### 修复

- **Hold 判定（短/零长 Hold、头 Miss、暂停）：** 尾事件先于头判定到达时改为延迟到头判定之后再解决；零长 Hold 在 `note.time` 之后、判定窗口内按下不再先判尾 Miss，按中/晚按均得到头→尾双 Perfect；头 Miss 截止时才一并解决短 Hold 尾，长 Hold 尾仍在 `endTime` 判定，记录始终按头→尾、时间单调排列。
- **暂停误判：** 暂停时新增 `GameSession::dropInputBindings()`，只清空物理槽位绑定而不强制松手，恢复后继续按住的长条不再被误判尾 Miss；暂停/失焦不再向判定层注入虚假松开事件。
- **音符贴图与渲染：** 资源包切换后立即失效并重建贴图缓存；贴图缺失不再缓存空纹理，后续换包可恢复；资源包 `hit_fx` 播放结束后不再回落内置短环；音符贴图宽高比优先用实际贴图尺寸；命中特效同样受舞台裁剪；文本顶点不再因预留容量不足而在字形中间强制出队（修复字体图集污染/绘制错乱）；`drawImageQuad` 子矩形 UV 夹取到 [0,1]。
- **音频：** `startAt()`/`resume()` 失败时不再把 `Paused` 回滚成 `Stopped`、不再破坏暂停位置；暂停后恢复失败仍保持暂停；移除对播放流误用的 `SDL_PauseAudioStreamDevice`；MP3 不再整曲解码来探测时长（仅 WAV/FLAC 走长度提示）；非正常结束一律按解码错误处理并清理解码器；错误信息统一 UTF-8 路径。
- **资源包安全与解析：** 拒绝绝对路径、`..` 穿越、Windows 保留设备名、尾点/尾空格与冒号；`manifest` 与散装包同时扫描并按 id 排序，重复 id 以 manifest 优先；数值拒绝 NaN/Inf，`hitFxDuration`/`hitFxScale` 越界回退默认；支持 UTF-8 BOM；文本文件 16 MiB 上限；`preview` 仅接受安全相对路径。
- **曲库与导入：** 拒绝大小写不敏感重名条目、保留设备名与穿越路径；根目录本身是包时继续扫描其余条目；子目录导入失败不阻断同目录其他包；MP3 探测跳过 ID3v2 标签并支持 128 KiB 帧搜索（含大 ID3 标签）；OGG 尾页扫描不再漏掉最后一个可能页头。
- **构建与工具：** 缺失测试源时配置期直接报错；`CMakePresets.json` 降为 version 5 并修正 `noTestsAction`；`respack_tests` 自动传入 `assets/presets`；`audio_smoke` 默认媒体目录改为 `build/test_media`；`asset_charts.py` 重叠检查容差；`capture_screenshots.ps1` 支持相对 `UserDir`。
- **命令行输出：** `enableParentConsole()` 只在标准输出/错误句柄无效时才附加父控制台并重开 `CONOUT$`；此前无条件重开会丢弃 `--help`、`--version` 与参数错误在重定向或调用方捕获时的输出（如 `rasterbeat --version > out.txt`），现可正常输出并保留退出码。
- **其他：** 无设置文件时“减少动效”跟随系统偏好；`--version`、日志头、关于页与资源文件版本统一由 `RB_VERSION`（`0.1.0dev3`）驱动。

### 变更

- 应用版本改为 `0.1.0dev3`，并改为由 CMake 生成 `resources/version.rc.in` 注入版本号（FileVersion 仍为四段数字 `0.1.0`）。`README` 与主指引的适用版本同步更新。
- **并入 `v0.1.0-dev.2` 的成果**：默认 Phigros 风格选歌页、斜切/多边形渲染原语、四难度/成绩/预览/转场、6 首 Phira 社区演示曲（本地/U 盘备份，不进入公开仓库；本地工作区重新整理后另含官方《Chronologika》IN/HD 验证谱，本地共 11 个条目）、`--page select|phigros` 等 CLI 与 `phigros_select_smoke`；选歌页文档与截图一并保留。`ctest` 现为 7 组。
- 已在设置中选中的资源包若缺失，启动时自动清空无效选择并回退内置皮肤。
- 5 套社区资源包（`assets/presets/`：毛玻璃、像素危机、未花主题、樱、星遗物）自本版起纳入仓库与发行包，随所有 dev 版本一并提交；移除 `.gitignore` 的排除规则，`README`、主指引、资源包指南与 `assets/NOTICE-来源与许可.md` 的来源/署名说明同步更新（版权归各作者，保留署名与来源）。

### 已知限制

- 仍只验证 Mesa llvmpipe 软件渲染；真实 GPU、非 100% DPI 与多显示器未实测。
- 选歌页四难度共用同一可玩谱面；触摸滑动未实现；`src/phi` 与 Phira 全站 UI 仍是下一阶段。
- RPE 多层/父子线事件、`visibleTime`、官谱零长 Hold、计分公式、指针旋转与输入时间戳掉帧未在本版处理；资源包 Hold 图集与打击音仍未接入。
- 节点式玩法编辑器、Lua 扩展、谱面编辑器与打包尚未实现；许可证未确定。

---

## v0.1.0-dev.2 — 2026-12-17

### 新增

- **Phigros 风格选歌页（默认启动）**：全屏 `skewX(-15°)` 斜切布局、全屏模糊曲绘背景、左侧可滚动曲目列表、右侧大曲绘（内容正放裁切）、四难度线性图标 + 选中光束、曲绘署名、圆形小头像、底部四难度格 + 7 位分数 + 准确率 + `NEW`、开始按钮、玩家条折叠/展开；点击/滚轮/`Esc`；2s 斜切黑幕转场后进入游玩。
- **选歌联动与数据**：四难度 EZ/HD/IN/AT（显式 `EZRanking/HDRanking/INRanking/ATRanking` 或从 `Level` 回退）、排序 默认/难度/名称、选曲/难度/成绩/预览同步；成绩按曲目+难度持久化到 `records.json`，手玩结算写入、自动演示不写；`--demo-records` 仅内存种子。
- **15 秒预览音频**：从 `SliceAudioStart` 起循环，1s 淡出/淡入，切歌重载、切难度不重启、离开/设置/开始停止；跟随设置音量；设备不可用静默降级。
- **渲染器斜切/多边形原语**：`Parallelogram`、`fillParallelogram/fillSkewedRect`、`drawParallelogramImage/drawSkewedImage`（图片正放、斜形裁切）、`fillTriangle/fillConvexPolygon` 与渐变版本；`render_smoke --skew-demo` 40 项像素断言。
- **6 首 Phira 社区演示曲（本地/U 盘备份，不进入公开仓库）**：《人是猫》《little explorer》《City of Ashes》《Babaroque (Original Mix)》《GOODWORLD》《Chronostasis 2021》，落在 `assets/charts/community-01..06-*`，每首附 `SOURCE.md`、保留 `info.yml`、补齐定数/预览起点/署名；旧 3 首原创保留为公开 clone 回退（本地共 11 个条目）。另于 2026-12-18 加入官方 Phigros《Chronologika（天文钟）》IN Lv.13 / HD Lv.9 两张验证谱（`community-07-chronologika`、`community-08-chronologika-hd`，官方谱面、仅本地验证，不进入公开仓库/发布包；用于高难与复杂谱面稳定性验证）。
- **CLI / 测试**：`--page select|phigros`、`--song`、`--difficulty ez|hd|in|at`、`--sort default|difficulty|name`、`--demo-records`；新增 `phigros_select_smoke`（296 checks + 14 张截图）；`render_smoke --skew-demo`。
- 选歌页 1440×780 / 1280×800 / 1920×1080 响应式与 6 张实拍截图；旧 Fluent 页面截图按 9 条目（6 Phira + 3 原创）阶段重拍；12-18 加入 Chronologika 后未重拍。

### 变更

- **默认启动页由 Fluent 谱面库改为 Phigros 选歌页**；左上返回箭头回 Fluent 谱面库，设置进 Fluent 设置页；Fluent 侧栏新增“选歌”入口；从选歌页开始游玩后，暂停/结算返回“返回选歌”并保持选中曲目/难度与本次成绩，从曲库卡片进入仍返回曲库。
- 曲库本地 11 个条目（6 首 Phira 社区曲 + 官方《Chronologika》IN/HD + 3 首原创）、公开 clone 3 首原创 + 用户导入；`integration_tests` 改为动态条目断言（本地 11 条目 14508 assertions；社区曲只验证可加载，不跑长 autoplay）。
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
| 本地曲库固定 3 首演示曲 | 本地 11 个条目（6 首 Phira 社区曲 + 官方《Chronologika》IN/HD + 3 首原创）；公开 clone 3 首原创 | 无需迁移；社区目录可整体删除；`integration_tests` 已动态断言 |
| `tests` 6 组 | 7 组（新增 `phigros_select_smoke`） | 无需迁移；`ctest` 全部运行 |

### 已知限制

- 一个曲目条目只有一张可玩谱面，EZ/HD/IN/AT 共用；成绩按难度分别记录；四难度独立谱面映射未实现。
- 社区演示曲与官方《Chronologika》验证谱未获再分发许可，仅本地/备份；公开仓库与发布包不含其音频/曲绘/谱面；README 截图含本地社区曲画面，仅作演示记录。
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
| v0.1.0dev3 | 2026-12-18 | 修复批次：Hold 判定与暂停、贴图缓存/渲染、音频状态与解码、资源包/曲库安全、构建脚本；并入 v0.1.0-dev.2 选歌页；5 套社区资源包随仓库/发行包分发；版本 `0.1.0dev3` | — |
| v0.1.0-dev.2 | 2026-12-17 | Phigros 风格选歌页（默认）、斜切渲染原语、四难度/成绩/预览、6 首 Phira 社区演示曲（本地-only） | — |
| v0.1.0-dev | 2026-12-16 | 首个可运行开发快照：读谱、游玩、Fluent 3 UI、社区谱面/资源包 | — |
