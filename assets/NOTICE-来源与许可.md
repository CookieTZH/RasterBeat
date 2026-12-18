# 素材来源与许可（NOTICE）

本文说明 RasterBeat 仓库与本地构建中各类素材的来源、署名与再分发边界。仓库不包含任何 Phigros 官方拆包素材，也不包含 Phira 的默认素材或源代码。

## 1. 原创演示内容

`assets/charts/{glass-current,neon-raster,signal-horizon}/` 与 `assets/covers/` 下的 3 首演示曲目、3 张封面与 3 份官方 v3 格式谱面均为本项目原创，由 `scripts/generate_assets.py` 及其 `asset_*.py` 程序化合成或绘制。

| 曲目 | 音频 | 封面 | 谱面 | 曲师 / 谱师 | 曲绘署名 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| Glass Current | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat | RasterBeat Visual Lab |
| Neon Raster | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat | RasterBeat Visual Lab |
| Signal Horizon | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat | RasterBeat Visual Lab |

这些内容不模仿、不采样任何官方曲目、曲绘或谱面；演示谱的昵称、曲名、谱师名均为本项目自用。旧 3 首的 `chart.json` 仅把 `illustrator` 字符串改为 `RasterBeat Visual Lab`（音符/事件/音频/封面未变）。

## 2. 图标

应用图标由项目方提供：

- `doc/img/icon.png`：品牌图标原图（256×256）。
- `resources/icon.png` 与 `assets/icon.png`：从 `doc/img/icon.png` 复制。
- `resources/rasterbeat.ico`、`resources/rasterbeat-round.ico`：项目方提供的多尺寸图标，来自 `D:\RasterBeat\icon\`。

本项目未重绘、未替换图标；图标版权归项目方或其授权来源所有。图标不是 Phigros 官方 Logo，也不表示与 Pigeon Games 存在关联或获得授权。选歌页的玩家头像与圆形小头像复用该图标。

## 3. 验证用谱面：Phira 社区演示曲 + 官方《Chronologika》（本地 / 备份，不随仓库分发）

`assets/charts/community-*` 共 8 个目录，已由 `.gitignore` 排除，不进入公开 Git 仓库与发布包；本地工作区与 U 盘备份保留。其中 `community-01..06-*` 为 6 首来自 **Phira 社区**的演示曲，使用 Phira 社区公开的谱面包，来源为 Phira 页面 `https://phira.moe/chart/<id>` / API `https://phira.5wyxi.com/chart/<id>`（2026-12-17 抓取）；`community-07-chronologika` 与 `community-08-chronologika-hd` 为 2026-12-18 加入的官方 **Phigros**《Chronologika（天文钟）》IN Lv.13 / HD Lv.9 验证谱（取自 Phigros 资源整理仓库 `7aGiven/Phigros_Resource`，官方谱面与曲绘，仅作本地高难/复杂谱面验证）。每曲的 chart id、上传者、标签、原包 URL 与改动见各自目录的 `SOURCE.md` 与 `info.yml`。

| 目录 | 曲目 | 曲师 | 谱师 | 曲绘 | Phira id | 原格式 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `community-01-renshimao` | 人是猫 | 张卡斯 feat.洛天依 | 芣苢子 feat.fuyi | 张卡斯 | 63591 | RPE 1.7 |
| `community-02-little-explorer` | little explorer | 天門/原田ひとみ | CatGames Says Good Night To Sion | ちこたむ/KIMちー | 15639 | RPE 1.4 |
| `community-03-city-of-ashes` | City of Ashes | RAI | 星幕_黧 | UK | 6278 | RPE 1.0.5 |
| `community-04-babaroque` | Babaroque (Original Mix) | cYsmix | 清水QR | Eric Dagley | 308 | RPE 1.1.3 |
| `community-05-goodworld` | GOODWORLD | EBIMAYO | 我 | EBIMAYO | 64 | RPE 1.1.3 |
| `community-06-chronostasis-2021` | Chronostasis 2021 | 黒皇帝 | [Clock - Pixel] | 黒皇帝（原 info 为 `?`，回退曲师） | 229 | 官方 v3 |
| `community-07-chronologika` | Chronologika（天文钟） | Hundotte | Ctymax vs. Barbarianerman | 幽灵星 | 官方 Phigros（`7aGiven/Phigros_Resource`，IN） | 官方 v3 |
| `community-08-chronologika-hd` | Chronologika（天文钟）HD | Hundotte | XMT小咩兔 | 幽灵星 | 官方 Phigros（`7aGiven/Phigros_Resource`，HD） | 官方 v3 |

**边界：** `community-01..06` 为 Phira 社区用户上传的第三方作品，`community-07/08` 为官方 Phigros 谱面/曲绘；均**未获再分发许可**，版权归各自原作者、原曲权利人（官方谱面与曲绘归 Pigeon Games）所有。开发期可在本地与 U 盘备份中使用；对外发行、公开仓库分发、发布包内置属于再分发，必须逐首取得授权或删除替换。`README` / `doc/` 中的选歌页截图含社区曲画面，仅用于记录本地演示效果；公开仓库与发布包不包含对应音频、曲绘与谱面。社区曲的元数据整理（`info.txt` 追加定数/预览起点、文件名规范、`SOURCE.md`）不改变原作品权属。

**格式说明：** `#6156 为了你唱下去`、`#12599 Hemisphere`、`#373 Apollo` 的谱面包为 PEC 文本格式，当前解析器不支持，未收录；`#15639` 谱面 JSON 约 35MB（81 条判定线），扫描约 1–3s；`GOODWORLD` 音频为 OGG，其余社区曲为 MP3；`Babaroque` 曲绘为 PNG，其余为 JPG。

## 4. 社区资源包（随仓库与发行包分发）

`assets/presets/` 收录 5 套 Phira / prpr 社区资源包。自 v0.1.0dev3 起，项目维护者决定将它们作为项目素材随 Git 仓库与所有 dev 发行包一并分发（不再仅本地使用；`.gitignore` 排除规则已移除）；版权仍归各作者所有，保留原署名、来源与授权提示。若作者提出异议，将在后续版本中移除对应素材。它们采用 Phira / prpr 社区资源包格式，来源为 PrprBako 候选清单，作者与授权情况如下。

| 目录 | 预设 | 作者 | 授权提示 |
| :--- | :--- | :--- | :--- |
| `01-frosted-glass` | 毛玻璃 | YN | 录视频需 @ 作者 |
| `02-pixelcrisis` | 像素危机 | XiKeZaI | 未明示授权范围 |
| `03-mika` | 未花主题 | 崩坏破碎之境 × White-clove | 标注“开源”，二创需授权；仅录视频可不 @ |
| `04-sakura` | 樱 | XingLuELEC | 二创 / autoplay 录制需获同意 |
| `05-relics-of-stars` | 星遗物 | narase_KASI | 未明示授权范围 |

逐包说明与原始清单见 `assets/presets/README.md` 与 `assets/presets/presets.json`；格式接入层说明见 `src/respack/README.md`。

**边界：** 随仓库/发行包分发不改变这 5 套预设的版权归属；使用、转载或二创时请遵守各作者明示（见上表与 `presets.json`），并保留署名与来源。新增资源包必须记录作者、来源与授权提示；不确认来源的素材不加入仓库。Phigros 官方拆包素材不进入资源包、仓库或发行包。`assets/charts/community-*` 社区演示曲不在本范围内，仍只允许本地/U 盘备份保留（见第 3 节）。

## 5. 字体与选歌页视觉素材

界面使用 Windows 系统字体：Segoe UI、Microsoft YaHei、Segoe MDL2 Assets 等；本项目不捆绑字体文件。`D:\RasterBeat\assets\fonts\` 中的 Phira 字体文件未复制进仓库，也未接入当前构建。

Phigros 风格选歌页**未引入原站/官方素材**：返回、排序、设置、开始、四难度线性图标、光锥与装饰全部由 `src/render/Renderer.*` 图元自绘；曲绘使用各曲原图；头像使用项目图标；字体使用系统字体。原规格允许阶段性使用原站图标/字体，本项目选择自绘/系统字体以降低版权风险；若后续要更贴近原站，可按 `doc/reference/phigros-web-ui-spec.md` §10 清单集中替换，不改布局代码。`D:\RasterBeat\assets\ui`、`style-refs` 等参考素材未进入仓库或选歌页。

## 6. 第三方代码与库

代码层面的第三方依赖及许可证文本位于 `third_party/licenses/` 与 `third_party/SDL3/share/licenses/`。

| 依赖 | 用途 | 许可 |
| :--- | :--- | :--- |
| SDL3 3.4.22 | 窗口、输入、音频设备、平台 | zlib |
| miniaudio | WAV / MP3 / OGG / FLAC 解码 | MIT / 0BSD |
| stb（stb_image、stb_truetype、stb_image_write、stb_vorbis） | 图像、字体栅格化、PNG 写出、Vorbis 解码 | MIT / Public Domain |
| nlohmann/json | 谱面与设置 JSON | MIT |
| miniz 3.1.2 | .pez / .zip 解包 | MIT |

资源包格式与 `info.yml` 字段语义参考了 Phira / prpr 社区实现；`src/respack/`、`src/phigros/` 为独立编写的兼容解析/界面层，不包含 Phira 的源代码或默认素材。Phira 界面规格与接口契约（`doc/reference/phira-ui-spec.md`、`src/phi/`）只作为下一阶段的参考，不参与当前构建，也不包含 Phira 素材。

## 7. 明确不做的事

- 不把 Phigros 官方拆包素材（音符、音效、曲绘、字体、UI、谱面）放入仓库、发行包或资源包。
- 不使用官方 Logo 作为产品图标，不冒充官方移植。
- 不把社区资源包改名冒用；转载、改编或再分发时保留原作者署名、来源与授权提示（5 套内置预设的随仓库/发行包分发由维护者决定，见第 4 节）。
- 不把未获授权的社区演示曲（`assets/charts/community-*`）提交到公开仓库或随安装包再分发。
- 不把原站截图/字体/图标直接拷入仓库；选歌页图标与光锥为自绘。

## 8. 相关文档

- [项目 README](../README.md)
- [谱面格式参考](../doc/reference/chart-format.md)
- [资源包指南](../doc/guides/resource-pack-guide.md)
- [Phigros 风格选歌界面指引](../doc/guides/song-select-guide.md)
- [Phigros 风格选歌界面规格](../doc/reference/phigros-web-ui-spec.md)
- [备份与恢复](../doc/dev/backup.md)
