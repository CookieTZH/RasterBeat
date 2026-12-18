# 素材来源与许可（NOTICE）

本文说明 RasterBeat 仓库与本地构建中各类素材的来源、署名与再分发边界。仓库不包含任何 Phigros 官方拆包素材。

## 1. 原创演示内容

`assets/charts/` 与 `assets/covers/` 下的 3 首演示曲目、3 张封面与 3 份官方 v3 格式谱面均为本项目原创，由 `scripts/generate_assets.py` 及其 `asset_*.py` 程序化合成或绘制。

| 曲目 | 音频 | 封面 | 谱面 | 署名 |
| :--- | :--- | :--- | :--- | :--- |
| Glass Current | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat |
| Neon Raster | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat |
| Signal Horizon | `audio.ogg` | `cover.png` | `chart.json` | RasterBeat Synth Lab / RasterBeat |

这些内容不模仿、不采样任何官方曲目、曲绘或谱面；演示谱的昵称、曲名、谱师名均为本项目自用。

## 2. 图标

应用图标由项目方提供：

- `doc/img/icon.png`：品牌图标原图（256×256）。
- `resources/icon.png` 与 `assets/icon.png`：从 `doc/img/icon.png` 复制。
- `resources/rasterbeat.ico`、`resources/rasterbeat-round.ico`：项目方提供的多尺寸图标，来自 `D:\RasterBeat\icon\`。

本项目未重绘、未替换图标；图标版权归项目方或其授权来源所有。图标不是 Phigros 官方 Logo，也不表示与 Pigeon Games 存在关联或获得授权。

## 3. 社区资源包（随仓库与发行包分发）

`assets/presets/` 收录 5 套 Phira / prpr 社区资源包。自 v0.1.0dev3 起，项目维护者决定将它们作为项目素材随 Git 仓库与所有 dev 发行包一并分发（不再仅本地使用）；版权仍归各作者所有，保留原署名、来源与授权提示。若作者提出异议，将在后续版本中移除对应素材。它们采用 Phira / prpr 社区资源包格式，来源为 PrprBako 候选清单，作者与授权情况如下。

| 目录 | 预设 | 作者 | 授权提示 |
| :--- | :--- | :--- | :--- |
| `01-frosted-glass` | 毛玻璃 | YN | 录视频需 @ 作者 |
| `02-pixelcrisis` | 像素危机 | XiKeZaI | 未明示授权范围 |
| `03-mika` | 未花主题 | 崩坏破碎之境 × White-clove | 标注“开源”，二创需授权；仅录视频可不 @ |
| `04-sakura` | 樱 | XingLuELEC | 二创 / autoplay 录制需获同意 |
| `05-relics-of-stars` | 星遗物 | narase_KASI | 未明示授权范围 |

逐包说明与原始清单见 `assets/presets/README.md` 与 `assets/presets/presets.json`；格式接入层说明见 `src/respack/README.md`。

**边界：** 随仓库/发行包分发不改变这 5 套预设的版权归属；使用、转载或二创时请遵守各作者明示（见上表与 `presets.json`），并保留署名与来源。新增资源包必须记录作者、来源与授权提示；不确认来源的素材不加入仓库。Phigros 官方拆包素材不进入资源包、仓库或发行包。

## 4. 字体

界面使用 Windows 系统字体：Segoe UI、Microsoft YaHei、Segoe MDL2 Assets 等；本项目不捆绑字体文件。`D:\RasterBeat\assets\fonts\` 中的 Phira 字体文件未复制进仓库，也未接入当前构建。

## 5. 第三方代码与库

代码层面的第三方依赖及许可证文本位于 `third_party/licenses/` 与 `third_party/SDL3/share/licenses/`。

| 依赖 | 用途 | 许可 |
| :--- | :--- | :--- |
| SDL3 3.4.22 | 窗口、输入、音频设备、平台 | zlib |
| miniaudio | WAV / MP3 / OGG / FLAC 解码 | MIT / 0BSD |
| stb（stb_image、stb_truetype、stb_image_write、stb_vorbis） | 图像、字体栅格化、PNG 写出、Vorbis 解码 | MIT / Public Domain |
| nlohmann/json | 谱面与设置 JSON | MIT |
| miniz 3.1.2 | .pez / .zip 解包 | MIT |

资源包格式与 `info.yml` 字段语义参考了 Phira / prpr 社区实现；`src/respack/` 为独立编写的兼容解析层，不包含 Phira 的源代码或默认素材。

## 6. 明确不做的事

- 不把 Phigros 官方拆包素材（音符、音效、曲绘、字体、UI、谱面）放入仓库、发行包或资源包。
- 不使用官方 Logo 作为产品图标，不冒充官方移植。
- 不把社区资源包改名冒用；转载、改编或再分发时保留原作者署名、来源与授权提示（5 套内置预设的随仓库/发行包分发由维护者决定，见第 3 节）。

## 7. 相关文档

- [项目 README](../README.md)
- [谱面格式参考](../doc/reference/chart-format.md)
- [资源包指南](../doc/guides/resource-pack-guide.md)
