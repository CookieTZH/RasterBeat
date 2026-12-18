# 外部参考项目评估：Nexgros / nex-phi / re-sim-phi

> 评估日期：2026-12-18（v0.1.0dev3 周期）｜ 目的：判断三个外部参考链接对 RasterBeat 的借鉴价值；为 v0.2.0 的节点图 / Lua / 谱面打包 / Phira 风格 UI 提供选型依据。
>
> 结论先行：**三者都不是 RasterBeat 的架构模板**；真正值得拿走的是「兼容性语义 + 打包/效果数据模型 + Phira 风格信息架构」。所有代码都有明确的许可边界（见第 4 节），当前 RasterBeat 无 `LICENSE`，只能**参考思路、不复制代码**。

## 1. 外部项目一览与访问结果

| 名称 | 地址 | 性质 | 许可 | 可借鉴度 |
| :--- | :--- | :--- | :--- | :--- |
| Nexgros 在线 Demo | `https://hypixice.github.io/nex-phi-ui/` | 静态站点，Nexgros v4.0.1-Web（玩家 + 曲库管理 + 社区市场） | 站点代码/素材未授权（见下） | 中：UX 信息架构、包格式 |
| `Hypixice/nex-phi-ui` | `https://github.com/Hypixice/nex-phi-ui` | Demo 的构建产物仓库（`index.html` + 579 KB 压缩 bundle + CSS + `phi-default.pack`） | **All Rights Reserved**，无 LICENSE 文件；README 禁止复制/修改/反编译/再分发；声称的 `ASSETS_LICENSE.md` 不存在 | 低：仅可看流程，不可复制 |
| `Hypixice/nex-phi` | `https://github.com/Hypixice/nex-phi` | **真正的引擎**：TypeScript + WebGL2，1 个 commit（`6fac615`，2026-12-06） | **MIT** | 高（有选择地）：时序、RPE 语义、`extra.json`、包格式、Hold 切片、打击音调度 |
| `Hypixice/re-sim-phi` | `https://github.com/Hypixice/re-sim-phi` | 归档的旧引擎（`sim-phi`/`phi-play` 血统），单 commit（main `fbb45dd…`，legacy 分支 `1046c4e6…`）；`engine/` 6,023 行单体 + `chart-converter/` | **GPL-3.0-only** | 中：RPE-Next 格式与判定语义参考，代码不可抄 |

关键事实：

- Demo 的「编辑器 / 节点图 / Lua / 导出」功能**全部不存在**（bundle 内 `editor`/`lua`/`node-graph` 计数为 0）。三个项目里没有任何编辑器或脚本运行时，v0.2.0 的编辑器只能自研。
- Demo 的引擎就是 `nex-phi`：`nex-phi-ui` 只是被闭源授权的宿主壳；UI 源码未公开，无法参考实现。
- `re-sim-phi` 与 Demo 无依赖关系；它是被 `nex-phi` 取代的上一代实现。
- 三份代码的「clean-room」宣称不能全信：`nex-phi` 的 `noise.ts`/`postfx.ts` 注释明言移植自 Phira/Phira-Pro（GPL-3.0），而 `re-sim-phi` 的 `shaders/rpe.ts` 自称逐字复制自 phire（GPL-3.0）、`shaders/presets.ts` 来自 Phira/prpr（GPL-3.0）。**凡带 GPL 来源的 shader/noise 部分一律不复制**，只按行为重写。

## 2. 三个项目的架构要点（只列与 RasterBeat 有关的部分）

### 2.1 Nexgros Demo（`nex-phi-ui` 构建产物）

- 技术栈：Vanilla JS + 手写 DOM，单个 ES module bundle；**无** React/Vue/Svelte/three/Pixi/vite/wasm/Worker；JSZip 3.10.2 + pako；WebGL2 玩法 + Canvas2D HUD；WebAudio；IndexedDB `phiplay` v1（charts/scores/profile）；localStorage `chapters`、`phi_last_chap`；CacheStorage `phiplay-assets-v1`；rAF 循环。
- 流程：启动/音频解锁 → Studio 启动页 → 光敏警告 → 标题 → 用户协议 → **章节选择**（封面轮播）→ 选曲 → 游玩 → 结算；另有设置、市场。章节统计 `{all, clear, fc, phi}`；示例章节「Turbogros」「默认合集」「Phigros 合集」「Phigros 特殊谱」。
- 选曲：排序（默认/名称/定数）、随机、封面/难度切换、分数/acc/评级；Mod 行：**Mirror / Auto Play / 练习模式 / 信息 / 操作**；课题模式三曲选托盘。操作：下载谱面到设备、删除、清除最佳成绩、**合并为多难度**、移动到其它章节。
- 结算：曲绘、分数、NEW BEST delta、评级、Max Combo、Accuracy、Perfect/Good/Bad/Miss、**Early/Late**。
- 设置分页：游玩（offset 三拍校准 `audio/calibration.ogg`、音符大小、背景暗度、打击音、实时音频、加载日志、键盘游玩、AA、低性能、宽高比、音乐音量、**自定义素材包导入/还原**、全屏、自动全屏）、账号与统计（rks；云存档是 stub）、其他、**Mod**（BlockArea 开关/噪域触摸拦截/精准边缘/关闭画面畸变/低性能 + FPS/帧时间/卡顿/掉帧/DOM 节点性能浮层）。
- 市场：Phira 社区谱面。API base `localStorage["nexgros_market_api_base"]`，默认 `https://api.phira.cn`，本地 pyapi `http://127.0.0.1:8787`；列表 `${base}/chart?...`（直连，pageNum 24）或 `${base}/api/charts?...`；图片代理 `${base}/api/proxy?url=`；直连模式浏览器下载 `.pez`，pyapi 模式自动下载+导入。
- 练习：区间 start/end + 0.25–2.5× 速度（Demo 里 0.5–1.5×），HUD 进度条高亮区间。
- **可借鉴**：章节→选曲→游玩→结算的信息架构；Mod 行/练习/三拍校准/性能浮层/自定义素材包/市场 API 契约；`.pez` 作为社区分发单元。
- **不可借鉴**：闭源 UI 的代码/CSS/布局/素材、`phi-default.pack`（Phigros 官方素材）、IndexedDB/CacheStorage/CORS 代理等 Web 宿主约束。

### 2.2 `nex-phi` 引擎（MIT，真正有参考价值的部分）

- 结构：`src/core/{types,bpm,easing,anim,speed}.ts`、`parsers/{rpe,pgs,pec,extra,archive,index}.ts`、`judge/{judge,input}.ts`、`audio/engine.ts`、`render/{renderer,gl,postfx,noise,noiseShader,noiseTextures,hud}.ts`、`resource/pack.ts`、`rpc/bridge.ts`、`player.ts`、`tests/core.test.mjs`。
- 时序：`BpmList` 用 float64，不做 1/32 量化；`SpeedTimeline(layers: SpeedEvent[][])` **对所有速度层做并集断点 + 梯形积分**，支持负速度、瞬移（1/256 s × 9999）、`heightAt` O(log N)；测试断言瞬移与负速度积分。RasterBeat 目前 `SpeedSpan` 只取「第一个非空层」，多层速度会漂移（`src/chart/Chart.cpp:1266–1330`）。
- 谱面语义：**不烘焙 mergeFather**，父子线在渲染时动态求值；每层 moveX/moveY/rotate/alpha 为独立可加轨道；RPE 100–170+、PGS v1/v3、PEC；控制曲线 `alphaControl/posControl/sizeControl/skewControl/yControl`；扩展轨道 `scaleX/tint/incline/text/%P%/gif/attachUI`。RasterBeat 目前不读 `father`、事件层只取首个非空层（`src/chart/Chart.cpp:806–820`）、无控制曲线/扩展轨道，`extra.json` 在 `src/app/Library.cpp:77,450` 被显式忽略。
- 渲染：WebGL2 批处理（4096 quads、8 float/顶点、环形 VBO 16）；Hold 用**单张贴图 UV 切片**（`renderer.ts:1064–1190`）：图集 `[tailTopPx, headBottomPx]`，0.45·texH 夹取，三段拼接（尾/身/头），负长度装饰 Hold 头尾反画。RasterBeat 已解析 holdAtlas（`src/respack/ResourcePack.hpp:47–54,137–143`）且 `drawImage` 支持 source 子矩形（`src/render/Renderer.cpp:1288`），三段 `drawImage` 即可，属低风险高收益。
- 判定/输入：每帧轮询 + 时间戳注入；`autoplay` 提前 60 ms 预调度打击音；Drag/Flick 在 ±160 ms 预判并预调度；`judgeImmediatePointer` 在 `pointerdown` 同步判定。窗口：Perfect ±0.08 s、Good ±0.16、Bad ±0.18；Hold 松手容差 0.2；lane 半宽 0.22；Flick 速度 0.01；分数 `(P+0.65G)/total*900000 + maxCombo/total*100000`，全 Perfect 1,000,000；评级 φ/V/S/A/B/C/F 在 1e6/960k/920k/880k/820k/700k；Early/Late + 平均/标准差；AP/FC。
- 音频：AudioContext `latencyHint:'interactive'`，采样级时钟 + PLL 平滑；>12 MB 用流式 `<audio>` 回退；噪声区域用 lowpass/highpass（1100/420 Hz ↔ 22k/20 Hz）。RasterBeat 的音频回调主时钟 + 事件队列更确定、可测，不要换成 WebAudio 架构。
- 效果/噪域：`extra.json` → `{effects, videos, noiseAreas}`；`effects` 带 `{start,end,shader,global,order,vars}`，`vars` 可为常量数/vec2/vec4 或 `{startTime,endTime,start,end,easingType,easingLeft,easingRight}` 轨道；内置 shader 用 `// %0.01%` 注释声明默认 uniform；GLSL ES 1.0→3.0 归一化；噪声区域（BlockArea）有 3 态管线、CPU `_DisplaceMap` 锯齿边、xor 奇偶、`isPointBlockedByNoise` 0.3 容差并接入判定。**`noise.ts`/postfx 内置 shader 有 GPL 来源气味，只可行为参考。** RasterBeat 目前没有 FBO 后处理管线；v0.2.0 可先预留 FBO 钩子，不急着做噪域。
- 打包：`.pez/.zip` 解包，`info.yml|txt` 合并，谱面自动探测（json 优先 / pec），`extra.json`，按角色推断（其他音频→打击音、图片→线贴图、`.fs/.glsl`→shader），基名回退、跳过 `__MACOSX/`；PhiPack 读取 `info.yml`（`hitFx`、`holdAtlas`、`holdAtlasMH`、`hitFxScale`、name/author/description）+ `click/drag/flick/hold(.png/_mh.png)`、`hit_fx.png`、`click/drag/flick.ogg`。
- 测试：仅 `tests/core.test.mjs` 约 6 个 `node:test`（缓动、BPM、速度积分、anim/text/control、合成 RPE/PGS/PEC、archive）+ 一条硬编码本地谱面路径的 benchmark。测试强度远不如 RasterBeat 的 `tests/*.cpp`（约 300 KB）；可借其测试向量（1/256 s × 9999 瞬移、负速度）进 `tests/chart_tests.cpp`。

### 2.3 `re-sim-phi`（GPL-3.0-only，旧引擎）

- 身份：`sim-phi` 的延伸（`phi-play` → re-sim-phi），`legacy/sim-phi` 是旧 SimPhiCore v1.5.9.2（51 文件）；main 保留全部 51 文件并新增 15 个（`shaderfx.ts`、`shaders/{presets,rpe}.ts`、`utils/noisefx|noiseShader|noiseTextures|easing|gif|VideoPreload|reader-route`、`practice-state.js`、`practice-ui.ts`、`ui/mdui.ts`、`buildInfo.ts`）；`engine/src/index.ts` 298 KB / 6,023 行，`core.ts` 39 KB。
- 架构：`index.ts` 是应用本体（设置/UI/上传/RPC/主循环/判定/长条/拖拽/滑键/练习/GIF 录制）；`core.ts` `Renderer` 管谱面模型、`prerenderChart`、`updateByTime`、`getGoodY`；`components/HitManager` 做接触手势状态机；`utils/` 读取器/音频/噪声；`shaderfx.ts` + `shaders/` 是 Phira `extra.json`/RPE-Next 的 WebGL 后处理；`rpcBridge.ts` 实现 `twphigros` postMessage（38 ops）。
- 时钟/判定：`performance.now()` 墙钟为主、音频为从；`mainLoop` 每帧轮询 contact 状态；Flick 是**手势**不是按键：`HitManager` 双阈值滞回（起 0.5699、停 0.28495 屏宽/秒，源自 Phira `FLICK_SPEED_THRESHOLD 0.8 * 275 / 386`，投影速度停止条件、`pendingFlick` 由 0.01 s 内最近 Flick 消费、`flicked` 闩锁）；窗口不对称：早 >0.16 判 Bad、>0.08 Good(Early)、±0.08 Perfect、−0.16…−0.22 Good(Late)、<−0.22 Miss；Drag/Flick 早判宽限 +0.07 且有 `preventBad`；拖拽需活动接触点；Hold 尾在 `deltaTime + holdSeconds < 0.2` 等待、<0 完成、断触 50 ms 容差；命中宽 = 画布宽 11.8125% 并按 `judgeArea` 与旋转做横向/纵向判定。这些是**对照 Phire/Phira 校验 RasterBeat 判定语义的索引**，不是要照搬的机制（轮询、帧数相关 Perfect 子标签、不可移植）。
- 格式：`chart-converter/` 纯 TS；`rpe2json.ts` 实现 beat 三元组、`bpmfactor`、`father`/`rotateWithFather`（子线世界坐标在转换时烘焙进位置）、`judgeArea`、`hitsound`、RPE `extended`、RPE-Next 轨迹采样（`trajectory.ts`，表达式 DSL/极坐标/参数/seed/128 段）、`blockAreaList`/`noiseAreaLayers` → 规范 `BlockAreaPGS`、`globalEvents`。`docs/RPE-Next-谱面格式.html` 是 RPE-Next 数据模型的最完整公开说明：beat 三元组、bpmfactor、缓动左右界+贝塞尔、轨迹表达式、噪域（绝对坐标、activeIntervals、每轨 move/rotate/scale/layers）、**`globalEvents`**（命名空间化类型列：`valueType`、默认/最小/最大/步长、`overlap`、`width`、`source{kind:builtin|mod,id,name,author,version}`、未知类型只读保留）、50 种 shader 事件（`vars` 轨道 + 图层顺序）、`RPEVersion` 自动升级规则（170 基础、210 轨迹、220 噪域、230 图层、240 globalEvents）、PEZ `info.txt`、导入识别与诊断等级。运行时 `globalEvents` 未执行、轨迹仅在导入时展开、shader 仅预览区、噪域未完成。
- 测试：35 个「契约测试」大多是对源码文本的正则断言，不是行为测试——不要学。
- 可借鉴：Flick 手势状态机阈值/滞回/消费模型；判定窗口与 hold/tail/judgeArea/预判保护清单；RPE-Next 数据模型（节点图/效果/全局事件/版本兼容）；解析边界（bpmfactor、father 烘焙、judgeArea、RPE 版本几何 75.375 vs 75.9375、f32 地板模拟、变速长条地板插值保持 0/9999 不连续）；后处理宿主设计（uniform 默认值注释、vars 轨道、1600/800 渲染目标上限、重循环检测）；PhiPack 校验与回退模式。
- 不借鉴：墙钟+轮询判定、6,023 行单体 + DOM 全局、Canvas2D/WebGL1 渲染栈、源码正则测试、lua 插件加载器的页面全局 `hook`。

## 3. 对 RasterBeat 的差距清单与优先级

按「对真实谱面兼容性 / 对 v0.2.0 的价值 / 风险」排序：

| 优先级 | 差距 | 依据 | 建议 |
| :--- | :--- | :--- | :--- |
| P0（先验证再动） | 真实 RPE/官方复杂谱的解析/判定差异 | `Chart.cpp` 不读 `father`、`eventLayers` 只取首层、无控制曲线；实测「天文钟」等复杂谱暴露的问题优先修 | 用本次社区谱面验证报告驱动；先修会导致错位/漏判/崩溃的项 |
| P1 | 多层速度并集 + 精确断点积分 | `Chart.cpp:1266–1330` 首层覆盖；`SpeedTimeline` 设计 | 重写为断点并集 + 梯形 + 左右极限（可加进 `chart_tests` 的 1/256 s×9999、负速度向量） |
| P1 | RPE 父子线动态折叠 + 每层可加轨道 | `nex-phi`/`re-sim-phi` 都做；RasterBeat 无 parent 概念 | 需谱面模型/判定/渲染联动，v0.2.0 前评估工作量；先统计目标谱面实际使用率 |
| P1 | Hold 单贴图三段 UV 切片 | `ResourcePack.hpp` 已解析 holdAtlas；`Renderer::drawImage` 已支持子矩形 | 低风险落地，替换 `PlayPage.cpp:119–127` 内置长条 |
| P1 | 打击音按音频时间线调度（含 autoplay 预调度） | 资源包自带 click/drag/flick.ogg 未播放；`audio_smoke` 已测设备时钟 | 在 miniaudio 回调按帧偏移混入；autoplay 提前 60 ms，手动命中立即播；v0.2.0 可玩性重点 |
| P2 | 控制曲线（alpha/pos/size/skew/y） | RPE 170 谱渐多 | 先看天线/目标谱使用率；`evalControlCurve(points, absDist, fallback)` 可重写 |
| P2 | 扩展轨道（text/%P%、tint、scaleX、incline、gif） | 渲染工作量大 | 拆分：tint/scaleX/incline 先做；text/gif 单独项目 |
| P2 | `.pez`/PhiPack/`extra.json` 数据模型 | 社区分发事实标准 | 以 `.pez` 为导入/导出单元；为节点图预留 `extra.json` 同构的 IR；PhiPack 作资源包契约 |
| P2 | 章节/选曲/练习/三拍校准/性能浮层/Early-Late 结算 | Demo UX；RasterBeat 为选歌页 + 三页 Fluent（谱面库/设置/关于）双轨 | 放入 `doc/dev/ui-overhaul-plan.md` 分阶段实施 |
| P3 | 噪域 BlockArea / 后处理 shader | 需 FBO；来源风险高 | v0.2.0 只预留 FBO 钩子；不复制 GLSL |
| 不做 | 换成 WebAudio/轮询判定/单体架构/Canvas/WebGL1 | 已优于对方 | 坚持音频回调主时钟 + 事件队列 + 确定性 `GameSession` |

## 4. 许可与合规

- **`nex-phi`：MIT**（LICENSE + package.json 均已核实）——可复用代码，但须保留版权与许可声明；`noise.ts` 与 `postfx.ts` 内置 shader 的注释显示其移植/对齐 Phira（GPL-3.0），**这两块不复制**；若复用 MIT 代码，在 `THIRD_PARTY`/NOTICE 中加 Hypixice 的 MIT 声明。
- **`nex-phi-ui`：All Rights Reserved，无 LICENSE**，README 明确禁止复制、修改、反编译、二次分发，且引用的 `ASSETS_LICENSE.md` 缺失；`phi-default.pack` 使用 Phigros 官方素材。**不复制任何 UI 代码/CSS/布局/素材/默认包**，只参考信息架构与交互流程。
- **`re-sim-phi` / `sim-phi` / `phire` / `phira` / `prpr`：GPL-3.0-only**——任何代码、GLSL、shader 预设、噪声渲染的复制都会让 RasterBeat 成为衍生作品，分发时必须按 GPL-3.0 提供完整对应源码与声明，且不能闭源。当前 RasterBeat **无 `LICENSE`**（默认保留所有权利），因此在这些素材上只能**读语义、重写实现**，不复制 `shaders/`、`utils/noise*`、`shaders/rpe.ts`、`shaders/presets.ts` 或 `HitManager.ts` 字面代码。
- **RasterBeat 自身**：仓库目前无 `LICENSE`（仅 `assets/NOTICE-来源与许可.md`）。在公开分发 exe/release 前应明确许可证（自研代码可选一个许可证；第三方依赖按各自许可保留文本）。本次 v0.1.0dev3 发布前需至少补齐：许可证决定或明确「源码可见、许可待定」的说明、NOTICE 中第三方与社区素材边界、MIT 代码（若引入）的声明。
- **社区素材**：用户已明确自本阶段起 5 套资源包随仓库与 dev 版本一并分发（版权归原作者，保留署名；见 `assets/NOTICE-来源与许可.md`）；Phigros 官方拆包素材（谱面/音频/曲绘）仅用于本地测试夹具，是否随仓库分发需单独决策——建议测试夹具不入库或放在明确标注的 `tests/media/` 并遵守用户决定。

## 5. 最终建议（是否值得借鉴）

1. **Nexgros Demo（在线）+ `nex-phi-ui` 仓库：值得看，不值得学实现。** 作为「Phira 风格玩家 + 曲库 + 市场」的成品参照，用来对齐选曲/结算/设置/练习/性能浮层的交互与信息架构；UI 与素材全部闭源/官方素材，**一行代码一个素材都不要拿**。
2. **`nex-phi` 引擎（MIT）：值得有选择地研究，是三者中唯一可复用代码的。** 重点读 `core/speed.ts`、`core/anim.ts`、`parsers/rpe.ts`、`parsers/extra.ts`、`parsers/archive.ts`、`judge/judge.ts` 的打击音预调度、`render/renderer.ts` 的 Hold 切片、`resource/pack.ts`；**排除** `render/noise*` 与 `postfx` 内置 shader。先修 RasterBeat 的多层速度/Hold 切片/打击音，再评估父子和控制曲线；不要用它的 WebAudio/轮询/无 ECS 结构替换现有确定性引擎。
3. **`re-sim-phi`（GPL-3.0）：作为 RPE-Next 规格与 Phire/Phira 判定语义的参考索引，不复制代码。** `docs/RPE-Next-谱面格式.html` 是节点图/Lua/效果系统的数据模型输入（`globalEvents` 的来源/版本/只读保留、轨迹表达式、噪域/图层、`extra.json` 同构），`chart-converter` 是解析边界清单，`HitManager` 是 Flick 手势与判定窗口的校验清单。它的架构（6,023 行单体、墙钟轮询、Canvas/WebGL1）明确不学。
4. **对 v0.2.0 的直接含义**：编辑器/Lua/节点图三者都没有现成实现可抄；可以确定的只有「编译目标 IR」（`extra.json` + RPE-Next 数据模型）与「分发单元」（`.pez`/PhiPack）。因此 v0.2.0 应先做：真实谱面兼容性（本次验证）、`.pez`/PhiPack 契约、效果/噪域 IR 与 FBO 预留，再进入编辑器与 Lua；UI 大调整按 `doc/dev/ui-overhaul-plan.md` 双轨演进（选歌页保持 Phigros 风格，其余页面在 Fluent 3 内增量重排；是否全站 Phira 化待评审），不照搬 Nexgros 的 Web 壳。

## 6. 参考与复现

- 仓库/提交：`Hypixice/nex-phi@6fac615`（MIT）；`Hypixice/nex-phi-ui@4f27785`（ARR）；`Hypixice/re-sim-phi@fbb45dd`（GPL-3.0，main）与 `legacy/sim-phi@1046c4e6`。
- 研究副本（本机临时目录，可清理）：`C:\Users\ITEx\AppData\Local\Temp\rb_research\{nex-phi-ui, re-sim-phi, nex-phi-src}`。
- 在线：Demo `https://hypixice.github.io/nex-phi-ui/`；引擎测试页 `https://hypixice.github.io/nex-phi/`；Phira 市场 API `https://api.phira.cn/chart`。
- 相关文档：`doc/dev/chart-validation-report.md`（真实谱面验证）、`doc/dev/ui-overhaul-plan.md`（下一轮 UI 演进方案）、`doc/reference/phira-ui-spec.md`（既有 Phira UI 规格）、`assets/NOTICE-来源与许可.md`。
