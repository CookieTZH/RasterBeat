# 更新记录

> [!NOTE]
>
> 版本号遵循 `<主>.<次>.<修订>`；预发布用 `-dev.N`。只追加，不改写历史条目。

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
| v0.1.0-dev | 2026-12-16 | 首个可运行开发快照：读谱、游玩、Fluent 3 UI、社区谱面/资源包 | — |
