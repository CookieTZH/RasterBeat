# 更新记录

> [!NOTE]
>
> 版本号遵循 `<主>.<次>.<修订>`；预发布在修订号后追加 `dev.N`（如 `0.1.0dev3`）。只追加，不改写历史条目。

## v0.1.0dev3 — 2026-12-18

### 修复

- **Hold 判定（短/零长 Hold、头 Miss、暂停）：** 尾事件先于头判定到达时改为延迟到头判定之后再解决；零长 Hold 在 `note.time` 之后、判定窗口内按下不再先判尾 Miss，按中/晚按均得到头→尾双 Perfect；头 Miss 截止时才一并解决短 Hold 尾，长 Hold 尾仍在 `endTime` 判定，记录始终按头→尾、时间单调排列。
- **暂停误判：** 暂停时新增 `GameSession::dropInputBindings()`，只清空物理槽位绑定而不强制松手，恢复后继续按住的长条不再被误判尾 Miss；暂停/失焦不再向判定层注入虚假松开事件。
- **音符贴图与渲染：** 资源包切换后立即失效并重建贴图缓存；贴图缺失不再缓存空纹理，后续换包可恢复；资源包 `hit_fx` 播放结束后不再回落内置短环；音符贴图宽高比优先用实际贴图尺寸；命中特效同样受舞台裁剪；文本顶点不再因预留容量不足而在字形中间强制出队（修复字体图集污染/绘制错乱）；`drawImageQuad` 子矩形 UV 夹取到 [0,1]。
- **音频：** `startAt()`/`resume()` 失败时不再把 `Paused` 回滚成 `Stopped`、不再破坏暂停位置；暂停后恢复失败仍保持暂停；移除对播放流误用的 `SDL_PauseAudioStreamDevice`；MP3 不再整曲解码来探测时长（仅 WAV/FLAC 走长度提示）；非正常结束一律按解码错误处理并清理解码器；错误信息统一 UTF-8 路径。
- **资源包安全与解析：** 拒绝绝对路径、`..` 穿越、Windows 保留设备名、尾点/尾空格与冒号；`manifest` 与散装包同时扫描并按 id 排序，重复 id 以 manifest 优先；数值拒绝 NaN/Inf，`hitFxDuration`/`hitFxScale` 越界回退默认；支持 UTF-8 BOM；文本文件 16 MiB 上限；`preview` 仅接受安全相对路径。
- **曲库与导入：** 拒绝大小写不敏感重名条目、保留设备名与穿越路径；根目录本身是包时继续扫描其余条目；子目录导入失败不阻断同目录其他包；MP3 探测跳过 ID3v2 标签并支持 128 KiB 帧搜索；OGG 尾页扫描不再漏掉最后一个可能页头。
- **构建与工具：** 缺失测试源时配置期直接报错；`CMakePresets.json` 降为 version 5 并修正 `noTestsAction`；`respack_tests` 自动传入 `assets/presets`；`audio_smoke` 默认媒体目录改为 `build/test_media`；`asset_charts.py` 重叠检查容差；`capture_screenshots.ps1` 支持相对 `UserDir`。
- **命令行输出：** `enableParentConsole()` 只在标准输出/错误句柄无效时才附加父控制台并重开 `CONOUT$`；此前无条件重开会丢弃 `--help`、`--version` 与参数错误在重定向或调用方捕获时的输出（如 `rasterbeat --version > out.txt`），现可正常输出并保留退出码。
- **其他：** 无设置文件时“减少动效”跟随系统偏好；`--version`、日志头、关于页与资源文件版本统一由 `RB_VERSION`（`0.1.0dev3`）驱动。

### 变更

- 应用版本改为 `0.1.0dev3`，并改为由 CMake 生成 `resources/version.rc.in` 注入版本号（FileVersion 仍为四段数字 `0.1.0`）。`README` 与主指引的适用版本同步更新。
- 已在设置中选中的资源包若缺失，启动时自动清空无效选择并回退内置皮肤。
- 5 套社区资源包（`assets/presets/`：毛玻璃、像素危机、未花主题、樱、星遗物）自本版起纳入仓库与发行包，随所有 dev 版本一并提交；移除 `.gitignore` 的排除规则，`README`、主指引、资源包指南与 `assets/NOTICE-来源与许可.md` 的来源/署名说明同步更新（版权归各作者，保留署名与来源）。

### 已知限制

- 仍只验证 Mesa llvmpipe 软件渲染；真实 GPU、非 100% DPI 与多显示器未实测。
- RPE 多层/父子线事件、`visibleTime`、官谱零长 Hold、计分公式、指针旋转与输入时间戳掉帧未在本版处理；资源包 Hold 图集与打击音仍未接入。
- 节点式玩法编辑器、Lua 扩展、谱面编辑器与打包尚未实现；许可证未确定。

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
| v0.1.0dev3 | 2026-12-18 | 修复批次：Hold 判定与暂停、贴图缓存/渲染、音频状态与解码、资源包/曲库安全、构建脚本；版本 `0.1.0dev3` | — |
| v0.1.0-dev | 2026-12-16 | 首个可运行开发快照：读谱、游玩、Fluent 3 UI、社区谱面/资源包 | — |
