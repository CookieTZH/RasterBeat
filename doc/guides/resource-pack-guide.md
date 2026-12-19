# RasterBeat 社区资源包指南

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `src/respack/`、`src/app/PlayPage.cpp`、`src/app/Pages.cpp`

本文说明怎样把 Phira / prpr 风格的社区资源包放进 RasterBeat、在设置里切换皮肤，以及当前构建实际用到哪些贴图与参数；不讲资源包格式的完整字段表，也不构成对任何社区包的再分发许可。

## 前置条件

- 已按[主指引](../guide.md)构建并启动 RasterBeat。
- 已取得资源包；`assets/presets/` 自带 5 套社区预设，自 v0.1.0dev3 起随仓库与发行包分发。
- 资源包应为 Phira 格式目录：包含 `info.yml`、`preview.png` 与音符贴图。当前构建只读取贴图与 `info.yml`，不播放资源包打击音。

## 先看清当前构建用到什么

资源包是**可选皮肤**：选中后替换音符外观与命中特效；判定、音频时钟、输入时间与计分完全不变。没有资源包或贴图缺失时始终回退内置 Fluent 绘制。

| 资源包内容 | 当前构建行为 |
| :--- | :--- |
| `click.png` / `drag.png` / `flick.png` | 替换 Tap / Drag / Flick 音符贴图；按贴图自身宽高比缩放，适配方画布与长条包 |
| `hit_fx.png` + `hitFx*` 参数 | 替换 Perfect / Good 命中特效序列帧；读取 `hitFx` 网格、`hitFxDuration`、`hitFxScale`、`hitFxRotate`、`hideParticles` |
| `colorPerfect` / `colorGood` | 用于命中粒子/特效颜色 |
| `hold.png` / `hold_mh.png` | **暂未使用**；Hold 始终使用内置 Fluent 长条绘制 |
| `click.ogg` / `drag.ogg` / `flick.ogg` / `ending` | **暂未使用**；当前构建不播放资源包打击音与结算音 |
| `preview.png` | 设置页资源包卡片的缩略图；缺失时显示图标占位 |
| `info.yml` 中未识别的键 | 忽略，不影响加载 |

> [!WARNING]
>
> 资源包只影响画面表现。不要试图用资源包改变判定窗口、音符时间或计分；这些值固定在内置代码中。

## 找到并启用本地预设

仓库在 `assets/presets/` 自带 5 套社区预设（来自 PrprBako 候选，已解包并写入 `presets.json`），自 v0.1.0dev3 起随仓库与所有 dev 发行包一并分发；版权归各作者所有，保留署名、来源与授权提示（见[素材来源与许可](../../assets/NOTICE-来源与许可.md)）。

| 目录 | 预设 | 作者 | 视觉特征 |
| :--- | :--- | :--- | :--- |
| `01-frosted-glass` | 毛玻璃 | YN | 磨砂玻璃半透明 + 霓虹描边 |
| `02-pixelcrisis` | 像素危机 | XiKeZaI | 像素描边双色分层，方形画布 |
| `03-mika` | 未花主题 | 崩坏破碎之境 × White-clove | 角色配色 + 蝴蝶结音符 |
| `04-sakura` | 樱 | XingLuELEC | 粉紫渐变 + 樱花描线 |
| `05-relics-of-stars` | 星遗物 | narase_KASI | 深空星尘 + 菱形尖刺，旋转特效 |

操作步骤：

1. 打开 **设置**，滚动到右下 **资源包** 卡片。
2. 卡片中列出 **内置（Fluent 绘制）** 与扫描到的资源包（缩略图、名称、作者、当前选中勾）；点击任意一项即可切换。
3. 点击左侧导航 **选歌** 回到选歌页，选好曲目后点 **开始**，Tap / Drag / Flick 与命中特效应使用所选皮肤；Hold 保持内置长条。
4. 选中 **内置（Fluent 绘制）** 可立即恢复默认外观；重启后选择保存在 `settings.json` 的 `resourcePack` 字段中。

成功标志：设置页选中项出现勾选；游戏内命中特效与音符贴图变化；日志出现 `[respack] active: <id>`。若所选包不在磁盘上，会提示“未找到资源包…已回退内置绘制”，并自动回到内置。

下图是选用 **星遗物 · Relics of Stars** 后同一谱面的实际画面：Tap / Drag 使用包的尖刺长条贴图，Perfect / Good 命中特效播放 `hit_fx` 序列帧；判定线、HUD 与内置版完全一致。

<p align="center">
  <img src="../img/app/app-09-game-pack.png" alt="星遗物资源包下的游玩画面：音符变成深色星尘尖刺贴图，命中位置出现白色星芒与圆环序列帧，HUD、判定线、连击与分数保持内置样式" width="70%">
</p>

> [!TIP]
>
> 想在不改设置的情况下截一张带皮肤的图，使用 `--pack <id>`：`.\build\rasterbeat.exe --page game --chart "Neon Raster" --at 17.1 --pack relics-of-stars --screenshot build\screenshots\game-pack.png`。`--pack` 只影响本次运行，不写入设置。

## 放入自己的资源包

RasterBeat 从两处扫描资源包；同一个包 ID 出现在两处时，用户目录优先。

| 位置 | 用途 | 是否随仓库分发 |
| :--- | :--- | :--- |
| `<exe 目录>/assets/presets/` | 仓库自带 5 套社区预设（可放 `presets.json` 或子目录包） | 是，自 v0.1.0dev3 起随仓库与发行包分发 |
| `%APPDATA%\CookieTZH\RasterBeat\respacks/` | 用户自行放置的资源包 | 否 |

1. 把完整资源包目录（含 `info.yml`）复制到 `%APPDATA%\CookieTZH\RasterBeat\respacks/`，或开发时放入 `assets/presets/`。
2. 回到 **设置** 页，点击 **重新扫描**（或重启应用）。
3. 资源包卡片出现新条目后点击选中；若没有出现，查看日志中的 `[respack]` 行与 `issue`。

最小目录示例：

```text
my-pack/
├─ info.yml          # name / author / render 参数 / 判定色
├─ preview.png       # 可选，设置页缩略图
├─ click.png         # Tap
├─ drag.png          # Drag
├─ flick.png         # Flick
├─ hit_fx.png        # 命中特效序列帧
└─ hold.png          # 当前构建不读取，可保留
```

`info.yml` 的 `hitFx`、`holdAtlas`、`colorPerfect`、`colorGood` 等键的解析规则见 `src/respack/ResourcePack.hpp` 与 `src/respack/README.md`；扫描结果会记录非致命解析问题，单个坏包不会阻断其他包。

## 版权与再分发边界

这 5 套预设是社区个人作品，**内置进安装包、公开仓库或发行包属于再分发**。各包作者要求不同，必须逐包核对。

| 预设 | 作者明示 |
| :--- | :--- |
| 未花主题 | “版权状态：开源”，二创需授权；仅录视频可不 @ |
| 樱 | 二创 / autoplay 录制需获同意 |
| 毛玻璃 | 录视频需 @ 作者 |
| 像素危机、星遗物 | 未明示授权范围 |

- 5 套社区预设自 v0.1.0dev3 起随仓库与发行包分发（维护者决定），版权归各作者所有；保留署名、来源与授权提示，作者提出异议时在后续版本移除对应素材。
- 使用、转载或二创时遵守各作者明示（见上表与 `presets.json`）；新增资源包必须记录作者、来源与授权提示，不确认来源的素材不加入仓库。
- 拿不到许可的，使用内置绘制或用自有素材按相同参数重画，不要直接把未获许可的贴图打包进发行包。
- 不把 Phigros 官方拆包素材放进资源包、仓库或发行包；社区规则同样禁止官方皮肤进二创包。
- 完整来源与署名见 [素材来源与许可](../../assets/NOTICE-来源与许可.md)、`assets/presets/README.md` 与 `presets.json`。社区演示曲（`assets/charts/community-*`）不在资源包再分发范围内，仍只允许本地/U 盘备份保留。

## 做完之后检查

- [ ] 设置页 **资源包** 卡片显示“内置（Fluent 绘制）”与至少一套本地预设，缩略图/名称/作者正常。
- [ ] 点击资源包后选中勾与“当前：…”文案变化；重启后仍保留选择。
- [ ] 游戏内 Tap / Drag / Flick 使用所选贴图，Perfect / Good 命中特效按 `hitFx` 参数播放；Hold 仍为内置长条。
- [ ] 选中内置后恢复默认外观；删除/改坏所选包时自动回退内置并给出提示。
- [ ] 日志中有 `[respack] active:` 与扫描数量；没有把社区包装进公开 Git 仓库。

## 常见问题

**资源包卡片里只有“内置”，没有预设**

确认 `assets/presets/` 是否随构建被复制到 `build/assets/presets/`（`--user-dir` 或自定义构建目录时尤其要检查），或把包放到 `%APPDATA%\CookieTZH\RasterBeat\respacks\` 后点 **重新扫描**。日志 `[respack] presets dir` / `user dir` 会显示实际路径。

**选中资源包后音符还是内置样子**

该包可能缺少 `click.png` / `drag.png` / `flick.png` 或加载失败；缺失的资源会自动回退内置。查看日志 `[respack] texture load failed` 与 `[respack] issue`。Hold 始终是内置长条，这是当前范围限制。

**资源包自带打击音没有响**

当前构建未播放资源包打击音；只有内置音乐与判定逻辑。打击音接入列为后续路线。

**`--pack` 的 id 怎么写**

使用资源包目录名或 `presets.json` 的 `id`，例如 `relics-of-stars`、`frosted-glass`；日志 `[respack] scanned:` 会列出实际 id。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；本地预设、设置页切换、皮肤范围、`--pack` 与版权边界 | lead |
| 2026-12-18 | v0.1.0dev3 | 5 套社区预设改为随仓库/发行包分发（版权归作者、保留署名）；同步修复批次资源包安全说明 | lead |

## 相关文档

- [主指引](../guide.md)
- [素材来源与许可](../../assets/NOTICE-来源与许可.md)
- [架构概览](../dev/architecture.md)
- [资源包接入层 README](../../src/respack/README.md)
