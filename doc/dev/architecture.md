# RasterBeat 架构概览

> [!NOTE]
>
> 适用版本 v0.2.0dev1 ｜ 更新 2026-12-19 ｜ 状态 稳定
>
> 对应代码 `src/`、`CMakeLists.txt`

本文说明当前可运行构建的分层结构、选歌与一次游玩的完整数据流，以及音频时钟、判定、渲染、导入与社区/联机之间的边界；不讲具体操作，操作见[主指引](../guide.md)、[选歌界面指引](../guides/song-select-guide.md)与[社区与联机指南](../guides/community-guide.md)。

## 分层与边界

当前构建是“读谱 / 游玩优先”的 Windows 原生应用。长期规划的节点式玩法、Lua 扩展与打包尚未实现；本架构只描述已经落地的模块。

```text
main.cpp / app/*          窗口、事件循环、页面、输入屏蔽、截图与自动演示 CLI
        │
        ├── chart/*       Chart 模型、官方/RPE 解析、ChartLibrary（扫描/导入/元数据）
        ├── audio/*       AudioEngine：SDL3 音频回调 + miniaudio 解码 + 音频主时钟
        ├── game/*        GameSession：确定性判定、Hold、自动事件队列、计分
        ├── phigros/*     Phigros 风格选歌：目录/成绩/布局/输入/预览/转场/绘制
        ├── render/*      OpenGL 3.3 批处理渲染器、字体/图标图集、纹理、截图、斜切/多边形原语
        ├── ui/*          Fluent 3 主题、动效与即时模式控件
        ├── community/*   在线搜谱、本地 RKS/TapTap 状态机、局域网房间协议与匹配
        ├── platform/*    SDL 窗口 + GL 上下文、DWM、图标、Mesa 软渲染适配
        └── respack/*     社区资源包（Phira / prpr 格式）解析与图集几何
```

| 模块 | 负责 | 不负责 |
| :--- | :--- | :--- |
| `src/app` | 页面与状态机、事件路由、输入到 `InputEvent` 的映射、游玩 HUD、暂停/结算、截图与自动演示模式 | 谱面字段解析、判定规则、GL 细节 |
| `src/chart` | 读取官方 v1/v3、RPE/PEZ，统一模型与 `floorPosition`；扫描曲库、导入文件夹/`.pez` | 绘制、播放、评分 |
| `src/audio` | 解码 OGG/MP3/WAV/FLAC，输出 48 kHz 双声道 F32；由 SDL 消费帧推导 `songTime` | 判定、音符匹配、UI |
| `src/game` | 判定窗口、Slot 绑定、Hold 尾判、Drag 自动、autoplay、计分与 AP/FC | 读时钟、读音频设备、绘制 |
| `src/phigros` | 选歌目录/实际难度定数、排序与查询、成绩 `records.json`、15s 预览音频、布局与命中区、2s 转场、选歌屏绘制；不自带窗口/GL 上下文 | 谱面解析、判定、游玩 HUD、Fluent 页面 |
| `src/render` | 单着色器批处理 2D 图形、SDF 圆角/阴影/描边、文本与图标、模糊封面、PNG 截图；斜切平行四边形/正放图片裁切/凸多边形与渐变（`Parallelogram`、`fillSkewedRect`、`drawSkewedImage`、`fillTriangleGradient`） | 业务状态、页面布局 |
| `src/ui` | 深/浅主题 token、控件、滚动裁剪、弹层/Toast、Windows 11 动效 | 游戏 HUD（由 `app` 直接画） |
| `src/community` | 搜谱（WinHTTP 调 Phira / Phigros 公开来源）、`.pez` 下载、本地 RKS 估算与 TapTap 设备码状态机、局域网 TCP 房间协议与匹配；不依赖 SDL/GL | 页面绘制、曲库导入、音频 |
| `src/platform` | Win32 HWND/DWM、窗口图标、ShellExecute、系统偏好、Mesa llvmpipe 自动配置 | 具体页面 |
| `src/respack` | `info.yml` 容错解析、包扫描、hit_fx/hold 图集 UV 与参数 | 资源包版权判断、贴图渲染 |

## 选歌与导航

默认启动页是 `Page::SongSelect`（`src/app/SongSelectPage.cpp` 接线 `rb::phigros::SongSelectScreen`）；Fluent 3 的谱面库/设置/关于/Manager/连接/好友页仍由 `src/app/Pages.cpp`、`CommunityPage.cpp`、`FriendsPage.cpp` 与 `src/ui` 绘制，两套视觉通过页面切换共存。`src/phi/` 的 Phira 线契约仍未接入构建，与选歌页无关。

**社区与联机接线（v0.2.0dev1）**：

- **线程模型**：`Search` 的网络请求由 `App` 用 `std::async` 在后台线程执行，完成后在 UI 线程回填结果并提示；同一时刻只允许一个搜索/下载任务，防止泄漏到曲库。`Profile::connectTapTap` 在 UI 线程非阻塞推进设备码状态机（轮询由 `update` 驱动），二维码 URL 不写日志/磁盘。`Room` 为单个非阻塞 TCP 套接字，由 `update` 轮询收发，不建线程；`LocalDuo` 在同一进程内创建第二个 SDL 窗口并共享 `AudioEngine` 主时钟。
- **页面数据流**：侧栏 `Page::Manager` / `Page::Connect` / `Page::Friends`；`--page manager|connect|friends` 可直接进入。`FriendsPage` 读 `settings_.multiplayer` / `lowSpecAccepted` 与当前选歌（当前谱面卡片）；`Room` 用 `matchId(chartPath, audioPath, difficulty)` 校验双方同曲同音频；结算/退出后回到选歌。`App::recordPlayResult()` 在非自动演示结算时同时写 `records.json` 与 `local-rks.json`。
- **低配门槛**：`belowRecommendation(ramMiB, cores)`（`< 7680 MiB` 或 `< 4` 线程）在启动时缓存为 `lowSpec_`；设置页据此显示“已了解后果”，未确认时“多人对战”开关被拒绝；取消确认会联动关闭多人对战。
- **同机双打**：`startLocalDuo` 为目标曲目创建第二个窗口与第二个 `GameSession`，两窗口分别绘制各自 HUD；`updatePlay` 用同一音频时钟推进两套判定；`--local-duo-test` 在内存中驱动事件完成倒计时、击打、暂停/恢复、结算、重试与返回，并把 `p1.png`/`p2.png` 写入用户目录。

```text
ChartLibrary.entries() ──► phigros::Catalog（info 扩展键/回退定数/排序）
                                  │
Input(鼠标/滚轮/Esc/Enter) ──► SongSelectScreen.update() ──► Action
                                  │                           ├─ Back      → Fluent 谱面库
                                  │                           ├─ Settings  → Fluent 设置
                                  │                           └─ Play（2s 转场后）→ App.startPlay(return=SongSelect, difficulty)
                                  ├─ 预览音频：模块自带 AudioEngine，SliceAudioStart + 15s 循环 + 1s 淡入淡出
                                  └─ 成绩：<pref>/records.json（非自动演示结算写；自动演示不写）
```

- **返回流**：从选歌进入游玩时 `playReturn_ = SongSelect`，暂停/结算返回按钮显示“返回选歌”；返回后 `reloadRecords()` 并保持选中曲目/难度。Fluent 谱面库不再启动游玩；`Esc` 在选歌页回 Fluent 谱面库。
- **实际难度**：每个 `LibraryEntry` 生成一个 `SongItem`，对应一张可玩谱面。内部保留 EZ/HD/IN/AT 四个槽位，但只启用该谱面对应的槽位，不派生定数。不同谱面可分别作为独立条目；成绩按 `songId + difficulty` 分键保存。`--song/--difficulty/--sort/--demo-records` 由 App 解析后调用模块 API；`--demo-records` 只装内存 overlay，不写盘。
- **选歌绘图**：左侧半透明斜带、选中行黑条、难度白块、底部详情条/白块、开始/返回按钮均为 `Parallelogram` 纯色填充；右侧曲绘用 `drawSkewedImage`（图片正放、按斜形裁切）；图标行/光束为自绘线条 + `fillTriangleGradient`；全屏背景用 `blurTexture` + 0.42 黑色 veil 与 0.3s 交叉淡入；图标深色衬底与署名投影用于亮色曲绘可读性（偏差见规格实现说明）。
- **社区演示曲**：`assets/charts/community-*` 由 `ChartLibrary` 作为 bundled 条目加载（排在原创前），已 `.gitignore`；公开 clone 只有 3 首原创，选歌模块按实际条目数自适应（3–11 个条目）；本地 `community-*` 另含 2026-12-18 加入的官方《Chronologika》IN/HD 验证谱。

## 一次游玩的完整数据流

```text
AudioEngine.startAt(0)
  │  SDL 音频回调按设备节奏消费 PCM
  │  songTime = 起始歌曲时间 + (已提交帧 − 已排队帧) / 48000
  ▼
App 帧循环（每个 SDL 事件循环帧）
  ├─ 收集按键/鼠标/触摸 ──► 以 raw songTime 为时间戳 ──► GameSession.onInput(InputEvent)
  ├─ GameSession.advanceTo(rawSongTime − 音频偏移)
  │     └─ 自动事件队列：Drag 自动命中、Miss 期限、Hold 尾判
  ├─ 渲染：GameScreen 读取 chart + states/records；HUD 读取 result/组合/进度
  └─ rawSongTime 达到 max(音频时长, contentEnd + 尾音) 且判定完成 ──► 结算
```

1. **时钟**：`AudioEngine::songTime()` 只由音频设备已消费的帧推导，不读取墙上时钟。`pause()` 取快照冻结，`resume()` 继续，`startAt()` 是唯一允许回退/跳变的入口。
2. **输入时间戳**：`App` 在收到按键/指针事件时读取当前 `raw songTime`，转换为 `InputEvent.time`；不使用帧序号或 `SDL_GetTicks` 作为判定时间。
3. **判定**：`GameSession` 以 `(输入时间, 音符时间)` 为唯一依据，按“时间距离 → 指针 x 距离 → 索引”选候选音符；自动事件进入按 `(time, kind, noteIndex)` 排序的优先队列，因此结果与 `advanceTo()` 的分块方式无关。
4. **视觉**：画面可用音频时钟锚定的显示插值（QPC 只用于帧间平滑），但该时间只用于绘制，不进入 `onInput` / `advanceTo`。HUD 的连击、分数、进度由 `PlayResult` 与时间线计算，暂停/结算遮罩使用真实时间做 UI 动效。

判定窗口与计分规则见[音频时钟与确定性判定](../adr/0001-audio-clock-source.md)与[谱面格式参考](../reference/chart-format.md)。

## 音频主时钟

`AudioEngine` 使用 SDL3 `SDL_OpenAudioDeviceStream` 打开默认播放设备，流格式为 F32 / 2 声道 / 48000 Hz；在 `SDL_AudioStreamCallback` 中以 1024 帧为粒度向流写入 PCM。PCM 由 miniaudio 在 `load()` 时解码为 48 kHz 双声道 F32；OGG Vorbis 通过 `third_party/stb/stb_vorbis.c` 的 `STB_VORBIS_HEADER_ONLY` 配方接入。

| 状态 / 操作 | 行为 |
| :--- | :--- |
| `init()` | 要求调用方已初始化 SDL 音频子系统；失败返回 `false` 并记录 `lastError`，不伪造时钟 |
| `load(path, fallback)` | 解码成功 → 以真实音频时长为准；缺失 / 解码失败 → 静音 PCM，`usingFallback()==true`，时长回退 `fallback`，时钟仍按静音帧推进 |
| `startAt(t)` | 清空队列，从 `t` 开始；`t` 超出时长时后续为静音，时钟继续走 |
| `pause()` / `resume()` | 冻结 / 从冻结值继续；暂停期间不消费帧 |
| `stop()` | 暂停设备并冻结在停止瞬间；不归零（重置用 `load` / `startAt`） |
| `ended()` | `duration > 0 && songTime >= duration`；仅表示到达媒体末尾，不自动停钟 |

线程模型：音频回调由 SDL 持流锁运行，回调内不再加锁；控制路径与 `songTime()` 用流锁串行化；生命周期用共享互斥。`AudioEngine` 不调用 `SDL_Quit`，析构时释放自己的流与设备。

## 判定与计分

`GameSession` 不依赖 SDL/OpenGL，也不读取任何时钟。每个音符的判定点：Tap / Drag / Flick 各 1 个，Hold 2 个（头、尾）；Fake 不参与。

| 规则 | 取值 |
| :--- | :--- |
| Perfect / Good / Bad | `|offset| ≤ 80 ms` / `≤ 160 ms` / `≤ 180 ms` |
| 超时 | 头 Miss 期限为 `note.time + 0.180 s + 1e-7`；恰在 +180 ms 仍可判 Bad |
| Drag | 自动 Perfect（普通与 autoplay 都是） |
| Hold | 头判 Perfect/Good 后可保持到尾；尾判 Perfect 并再计 1 个判定点；提前松手 / 头 Bad / 头 Miss 时尾 Miss |
| 计分 | `weighted = 20·P + 13·G`；`accuracy = weighted / (20·T)`；`score = floor(accuracy × 1,000,000)`（整数运算） |
| 标志 | AP = 全部判定点为 Perfect；FC = 无 Bad / Miss；cleared = `accuracy ≥ 0.70` |
| 空谱面 / 全 fake | `T = 0`：accuracy 0、score 0、AP/FC/cleared 均为 false |

自动事件队列按 `(time, kind, noteIndex)` 排序，`kind` 顺序为 `0 自动命中 < 1 Miss 期限 < 2 Hold 尾判`；`advanceTo` 只按队列顺序处理，不按音符数组顺序扫描。`records()` 按判定发生顺序记录每次头/尾判定，`states()` 按 `chart.notes` 下标提供渲染状态。

## 渲染与界面

- **Renderer**：单个 GLSL 330 着色器 + 批处理顶点；SDF 圆角矩形、渐变、描边、阴影、旋转、圆环、线条；`ImageOptions.fit`（Stretch / Cover / Contain）与 `source` 归一化子矩形支持封面、资源包图集帧；纹理 RAII；`blurTexture` 以 CPU 降采样 + 高斯生成环境背景；`saveScreenshot` 在 `endFrame` 后、`present` 前读出 PNG。
- **斜切与多边形（T6）**：`Parallelogram{x,y,w,h,bottomShift}` 上边锚定；`bottomShift<0` 为 CSS `skewX(-15°)`（顶边右移/底边左移）。`fillParallelogram/fillSkewedRect` 抗锯齿纯色填充；`drawParallelogramImage/drawSkewedImage` 让图片 UV/四边形保持正放、仅用斜形 mask 裁切（大曲绘、头像、图标衬底）；`fillTriangle/fillConvexPolygon` 与渐变版本用于光束与装饰；AA 由 `dFdx/dFdy` 归一化到 1 屏幕像素。每个斜切图/多边形独立 draw call，数量级几十。`render_smoke --skew-demo` 的 40 项像素断言覆盖斜向、裁切、tint/alpha/source、渐变与占位。
- **字体**：stb_truetype 动态字形图集；文本 Regular / SemiBold / Bold 与图标分别回退 Windows 系统字体（Segoe UI、Microsoft YaHei、Segoe MDL2 Assets 等）；缺失字体时文字跳过、图标占位，不画豆腐块，不崩溃。选歌页沿用系统字体，未打包 Exo / 思源黑体 / Saira。
- **Fluent 3 与动效**：主题 token 位于 `src/ui/Theme.*`；动效数值集中在 `src/core/Motion.hpp`：Direct Entrance `(0,0,0,1)` 167/250/333 ms、Existing Elements `(0.55,0.55,0,1)`、Gentle Exit `(1,0,1,1)` 167 ms、Fade linear 83 ms、Strong Entrance 三关键帧、WinUI 250/167/83 ms。`reduceMotion` 将时长压到 0。
- **选歌页**：默认全屏、无 Fluent 侧栏；`src/phigros/Layout.cpp` 以 1440×780 为基准做响应式（右侧按高度缩放并限制不与左列表重叠；1280×800/1920×1080 已验证）；150ms 入场黑幕、0.3s 背景/难度淡入淡出、0.3s 玩家条折叠、2s 斜切黑幕（`cubic-bezier(0.52,0.28,0.04,0.98)` 近似）；`--screenshot` 用 `skipIntro()` + 禁用预览取稳态。
- **玩法 HUD**：保持 Phigros 区域——左上暂停、顶部居中连击、右上 7 位分数、顶部进度条、中央判定线/音符；这些由 `src/app` 直接用 Renderer 绘制，其余界面用 `src/ui` 控件。
- **窗口**：`platform::createAppWindow` 建立 OpenGL 3.3 Core 上下文；DWM 深色标题栏/圆角/Mica 为尽力而为；本机为虚拟 GPU 时仅有 GDI Generic 1.1，`configureMesaSoftGL()` 在 exe 旁检测 `opengl32.dll` 并启用 `GALLIUM_DRIVER=llvmpipe`。Mesa 下 `SDL_DestroyWindow` 会挂起，应用与冒烟程序均采用 `shutdown → flush → std::_Exit(rc)` 快速退出。

动效与控件清单见 `src/ui/Ui.hpp`、`src/core/Motion.hpp` 与[主指引](../guide.md)。

## 曲库与导入

`ChartLibrary` 构造时扫描用户库（`<pref>/charts`）与附带只读库（`<exe>/assets/charts`），返回 `LibraryEntry` 列表与 `scanIssues`。条目 ID 为 `user:<相对目录>` 或 `bundled:<相对目录>`，用户库在前、附带库在后，各自按 ID 排序。本地附带库有 11 个目录（`community-01..08`：6 首社区演示曲 +《Chronologika》IN/HD 验证谱，另 3 首原创）；社区目录被 `.gitignore`，公开 clone 只有 3 首原创；测试按实际条目数动态断言。

`probeMp3` 读取带大 ID3v2 标签的 MP3 时，会先跳过标签再在 128 KiB 窗口内探测首帧；`city-of-ashes`（1.49 MB 内嵌封面）与 `babaroque`（约 300 KB）因此能得到真实音频时长（146.18s / 149.19s）并标记 `audioDurationKnown=1`，不再回退为 `contentEnd`。

导入流程：`importFolder` 复制到 `.importing-*` 临时目录；`importPackage` 解压 `.pez` / `.zip` 到临时目录并定位谱面包；验证成功后再改名为唯一目录（重名自动追加后缀），失败清理临时目录。扫描/导入跳过隐藏目录、符号链接与 `.importing*`；单文件默认上限 256 MiB、总量 1 GiB、条目 4096。安全细节见[谱面格式参考](../reference/chart-format.md)。

## 资源包

`src/respack` 是独立于渲染的业务层：解析 `info.yml`、扫描 `presets` 目录、计算 hit_fx / hold 图集 UV 与判定色；不依赖 SDL/OpenGL。5 套社区资源包自 v0.1.0dev3 起随仓库与 dev 发行包分发（`assets/presets/`，`.gitignore` 排除规则已移除，版权归作者、保留署名与来源），也可放在用户 `respacks/`；具体行为与版权边界见[资源包指南](../guides/resource-pack-guide.md)与 `assets/NOTICE-来源与许可.md`。社区演示曲 `assets/charts/community-*` 仍只保留在本地/U 盘备份。

## 构建与测试

`CMakeLists.txt` 生成 `rasterbeat`（Win32 GUI 子系统）与以下测试目标，全部注册到 CTest：

| 目标 | 覆盖 | 依赖 |
| :--- | :--- | :--- |
| `chart_tests` | 官方/RPE 解析、floorPosition、info、ChartLibrary 扫描/导入/安全 | 无 SDL / 无 GUI |
| `game_tests` | 判定窗口、Hold、Drag、autoplay、指针、确定性与计分 | 无 SDL / 无时钟 |
| `audio_smoke` | WAV/MP3/OGG/FLAC 解码、真实设备时钟、暂停/恢复/停止、静音回退 | SDL 音频（设备可选） |
| `render_smoke` | 渲染器/控件自测（25 项）、4 张烟雾截图与 `--skew-demo` 40 项斜切像素断言 | SDL + OpenGL（Mesa 可） |
| `phigros_select_smoke` | 选歌模块自测（322 checks）：Catalog/Records/预览窗口/布局/交互/转场/真实音频/截图 14 张 | SDL + OpenGL + 音频（Mesa 可） |
| `respack_tests` | info.yml 解析、图集几何、真实预设（可选） | 无 |
| `integration_tests` | 曲库动态条目（公开 3 首 / 本地 11 个条目）、原创建模 autoplay AP、DFJK/Space 模拟、导入/坏包/穿越、重名；社区曲只验证可加载，不跑长时 autoplay | 无 GUI |
| `room_tests` | 回环 TCP 房间：握手/房间码与谱面匹配、倒计时与对局同步、断线退出、私有地址校验、`matchId` 与低配判断 | 无 GUI（本机回环网络） |
| `profile_tests` | 本地 RKS：起始值/70% 门槛/27+3 槽位/满分与自动演示规则、`local-rks.json` 读写与校验；TapTap 状态机 | 无 |
| `search_tests` | 搜谱离线确定性：Phira/Phigros 来源解析、结果过滤、不覆盖已有下载文件、大小/超时错误映射 | 无（不访问网络） |

失败处理：导出/导入失败返回可读错误并在 UI 显示 Toast；音频设备不可用时 `AudioEngine::init()` 失败并由 App 提示，不进入无时钟假游玩（选歌页预览则静默降级）；GL 版本不足时窗口创建失败并给出 Mesa 提示；损坏设置/成绩回退默认值并保留原文件。

## 测试点与已知限制

- [ ] 判定边界（±80/±160/±180/超时）、Hold 提前松手、autoplay、分块确定性由 `game_tests` 覆盖。
- [ ] 官方/RPE 字段、导入安全、路径穿越、重名与限制由 `chart_tests` 覆盖。
- [ ] 导入会话、指针和弦、Space 槽位与全曲 AP 由 `integration_tests` 覆盖；社区曲扫描/可加载在本地 11 条目环境验证，公开 3 首环境通过动态断言。
- [x] 选歌目录/记录/预览窗口/布局/交互/转场/真实音频/14 张截图由 `phigros_select_smoke` 覆盖；斜切/裁切/多边形由 `render_smoke --skew-demo` 覆盖。
- [ ] 真实 GPU 驱动、非 100% DPI、长时间游玩与多显示器未在当前虚拟机验证；当前验证使用 Mesa llvmpipe。选歌页触摸滑动未实现。
- [ ] 一目录多谱面的独立难度映射未实现；玩家名/rks 固定、无个人资料页与点击音效。
- [ ] 局域网联机经 `room_tests`（同机回环 TCP）与房间界面冒烟验证，未做两台真实设备跨机实测；断线不重连，直接退出对战。
- [ ] TapTap 设备码流程用桩/模拟授权验证，未在真实 Client ID 下实机扫码；仅做身份确认，不保存凭证、不同步 RKS。
- [ ] 在线搜谱依赖 Phira / Phigros 外部公开来源，离线给出失败提示且不缓存；Phigros 来源只做检索、不能直接导入；PEC 文本谱面不收录。
- [ ] 节点式玩法编辑器、Lua 扩展、谱面编辑器与打包尚未实现，不在本架构范围内；`src/phi/` 的 Phira 线仍是下一阶段契约。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；记录模块边界、音频主时钟、判定、渲染与导入 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 新增 `src/phigros` 选歌流程、默认页/返回流、斜切渲染原语、成绩与预览、社区演示曲与 `probeMp3`；测试增 `phigros_select_smoke` | lead |
| 2026-12-18 | v0.1.0dev3 | 合并选歌页架构说明；资源包改为随仓库/发行包分发；同步修复批次（Hold 判定/暂停、贴图缓存、音频状态、资源包/曲库安全） | lead |
| 2026-12-19 | v0.2.0dev1 | 新增 `src/community`（搜谱/本地 RKS+TapTap/局域网房间）与同机双打线程模型；Manager/连接/好友页面；低配门槛；`ctest` 扩至 10 组（room/profile/search） | lead |

## 相关文档

- [主指引](../guide.md)
- [选歌界面指引](../guides/song-select-guide.md)
- [Phigros 风格选歌界面规格](../reference/phigros-web-ui-spec.md)
- [谱面格式参考](../reference/chart-format.md)
- [音频时钟决策记录](../adr/0001-audio-clock-source.md)
- [资源包指南](../guides/resource-pack-guide.md)
- [备份与恢复](../dev/backup.md)
