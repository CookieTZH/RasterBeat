# RasterBeat 架构概览

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `src/`、`CMakeLists.txt`

本文说明当前可运行构建的分层结构、一次游玩的完整数据流，以及音频时钟、判定、渲染与导入之间的边界；不讲具体操作，操作见[主指引](../guide.md)。

## 分层与边界

当前构建是“读谱 / 游玩优先”的 Windows 原生应用。长期规划的节点式玩法、Lua 扩展与打包尚未实现；本架构只描述已经落地的模块。

```text
main.cpp / app/*          窗口、事件循环、页面、输入屏蔽、截图与自动演示 CLI
        │
        ├── chart/*       Chart 模型、官方/RPE 解析、ChartLibrary（扫描/导入/元数据）
        ├── audio/*       AudioEngine：SDL3 音频回调 + miniaudio 解码 + 音频主时钟
        ├── game/*        GameSession：确定性判定、Hold、自动事件队列、计分
        ├── render/*      OpenGL 3.3 批处理渲染器、字体/图标图集、纹理、截图
        ├── ui/*          Fluent 3 主题、动效与即时模式控件
        ├── platform/*    SDL 窗口 + GL 上下文、DWM、图标、Mesa 软渲染适配
        └── respack/*     社区资源包（Phira / prpr 格式）解析与图集几何
```

| 模块 | 负责 | 不负责 |
| :--- | :--- | :--- |
| `src/app` | 页面与状态机、事件路由、输入到 `InputEvent` 的映射、游玩 HUD、暂停/结算、截图与自动演示模式 | 谱面字段解析、判定规则、GL 细节 |
| `src/chart` | 读取官方 v1/v3、RPE/PEZ，统一模型与 `floorPosition`；扫描曲库、导入文件夹/`.pez` | 绘制、播放、评分 |
| `src/audio` | 解码 OGG/MP3/WAV/FLAC，输出 48 kHz 双声道 F32；由 SDL 消费帧推导 `songTime` | 判定、音符匹配、UI |
| `src/game` | 判定窗口、Slot 绑定、Hold 尾判、Drag 自动、autoplay、计分与 AP/FC | 读时钟、读音频设备、绘制 |
| `src/render` | 单着色器批处理 2D 图形、SDF 圆角/阴影/描边、文本与图标、模糊封面、PNG 截图 | 业务状态、页面布局 |
| `src/ui` | 深/浅主题 token、控件、滚动裁剪、弹层/Toast、Windows 11 动效 | 游戏 HUD（由 `app` 直接画） |
| `src/platform` | Win32 HWND/DWM、窗口图标、ShellExecute、系统偏好、Mesa llvmpipe 自动配置 | 具体页面 |
| `src/respack` | `info.yml` 容错解析、包扫描、hit_fx/hold 图集 UV 与参数 | 资源包版权判断、贴图渲染 |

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
- **字体**：stb_truetype 动态字形图集；文本 Regular / SemiBold / Bold 与图标分别回退 Windows 系统字体（Segoe UI、Microsoft YaHei、Segoe MDL2 Assets 等）；缺失字体时文字跳过、图标占位，不画豆腐块，不崩溃。
- **Fluent 3 与动效**：主题 token 位于 `src/ui/Theme.*`；动效数值集中在 `src/core/Motion.hpp`：Direct Entrance `(0,0,0,1)` 167/250/333 ms、Existing Elements `(0.55,0.55,0,1)`、Gentle Exit `(1,0,1,1)` 167 ms、Fade linear 83 ms、Strong Entrance 三关键帧、WinUI 250/167/83 ms。`reduceMotion` 将时长压到 0。
- **玩法 HUD**：保持 Phigros 区域——左上暂停、顶部居中连击、右上 7 位分数、顶部进度条、中央判定线/音符；这些由 `src/app` 直接用 Renderer 绘制，其余界面用 `src/ui` 控件。
- **窗口**：`platform::createAppWindow` 建立 OpenGL 3.3 Core 上下文；DWM 深色标题栏/圆角/Mica 为尽力而为；本机为虚拟 GPU 时仅有 GDI Generic 1.1，`configureMesaSoftGL()` 在 exe 旁检测 `opengl32.dll` 并启用 `GALLIUM_DRIVER=llvmpipe`。Mesa 下 `SDL_DestroyWindow` 会挂起，应用与冒烟程序均采用 `shutdown → flush → std::_Exit(rc)` 快速退出。

动效与控件清单见 `src/ui/Ui.hpp`、`src/core/Motion.hpp` 与[主指引](../guide.md)。

## 曲库与导入

`ChartLibrary` 构造时扫描用户库（`<pref>/charts`）与附带只读库（`<exe>/assets/charts`），返回 `LibraryEntry` 列表与 `scanIssues`。条目 ID 为 `user:<相对目录>` 或 `bundled:<相对目录>`，用户库在前、附带库在后，各自按 ID 排序。

导入流程：`importFolder` 复制到 `.importing-*` 临时目录；`importPackage` 解压 `.pez` / `.zip` 到临时目录并定位谱面包；验证成功后再改名为唯一目录（重名自动追加后缀），失败清理临时目录。扫描/导入跳过隐藏目录、符号链接与 `.importing*`；单文件默认上限 256 MiB、总量 1 GiB、条目 4096。安全细节见[谱面格式参考](../reference/chart-format.md)。

## 资源包

`src/respack` 是独立于渲染的业务层：解析 `info.yml`、扫描 `presets` 目录、计算 hit_fx / hold 图集 UV 与判定色；不依赖 SDL/OpenGL。资源包放在 `assets/presets`（自 v0.1.0dev3 起随仓库与发行包分发）或用户 `respacks/`；具体行为与署名/来源说明见[资源包指南](../guides/resource-pack-guide.md)与 `assets/NOTICE-来源与许可.md`。

## 构建与测试

`CMakeLists.txt` 生成 `rasterbeat`（Win32 GUI 子系统）与以下测试目标，全部注册到 CTest：

| 目标 | 覆盖 | 依赖 |
| :--- | :--- | :--- |
| `chart_tests` | 官方/RPE 解析、floorPosition、info、ChartLibrary 扫描/导入/安全 | 无 SDL / 无 GUI |
| `game_tests` | 判定窗口、Hold、Drag、autoplay、指针、确定性与计分 | 无 SDL / 无时钟 |
| `audio_smoke` | WAV/MP3/OGG/FLAC 解码、真实设备时钟、暂停/恢复/停止、静音回退 | SDL 音频（设备可选） |
| `render_smoke` | 渲染器/控件自测（25 项）与 4 张烟雾截图 | SDL + OpenGL（Mesa 可） |
| `respack_tests` | info.yml 解析、图集几何、真实预设（可选） | 无 |
| `integration_tests` | 演示谱扫描、autoplay AP、DFJK/Space 模拟、导入/坏包/穿越、重名 | 无 GUI |

失败处理：导出/导入失败返回可读错误并在 UI 显示 Toast；音频设备不可用时 `AudioEngine::init()` 失败并由 App 提示，不进入无时钟假游玩；GL 版本不足时窗口创建失败并给出 Mesa 提示；损坏设置回退默认值。

## 测试点与已知限制

- [ ] 判定边界（±80/±160/±180/超时）、Hold 提前松手、autoplay、分块确定性由 `game_tests` 覆盖。
- [ ] 官方/RPE 字段、导入安全、路径穿越、重名与限制由 `chart_tests` 覆盖。
- [ ] 导入会话、指针和弦、Space 槽位与全曲 AP 由 `integration_tests` 覆盖。
- [ ] 真实 GPU 驱动、非 100% DPI、长时间游玩与多显示器未在当前虚拟机验证；当前验证使用 Mesa llvmpipe。
- [ ] 节点式玩法编辑器、Lua 扩展、谱面编辑器与打包尚未实现，不在本架构范围内。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；记录模块边界、音频主时钟、判定、渲染与导入 | lead |

## 相关文档

- [主指引](../guide.md)
- [谱面格式参考](../reference/chart-format.md)
- [音频时钟决策记录](../adr/0001-audio-clock-source.md)
- [资源包指南](../guides/resource-pack-guide.md)
- [备份与恢复](../dev/backup.md)
