# 包体预设（5 套）

从 PrprBako 候选里定下来的 5 套，已下载解包、补齐封面、写进 `presets.json`。

> [!NOTE]
>
> 自 v0.1.0dev3 起，这 5 套预设随 `assets/presets/` 一并进入 Git 仓库与所有 dev 发行包（`.gitignore` 排除规则已移除）。版权归各作者所有，保留 `presets.json` 中的署名、来源与授权提示；作者提出异议时在后续版本移除对应素材。详见 `assets/NOTICE-来源与许可.md`。

每个目录 = 一个完整的 Phira 格式资源包，结构一致：

```
0X-xxx/
├── preview.png      封面预览（你选的图）
├── info.yml         原始元数据
├── click.png / click_mh.png
├── drag.png  / drag_mh.png
├── flick.png / flick_mh.png
├── hold.png  / hold_mh.png
├── hit_fx.png       打击特效序列帧
└── click.ogg / drag.ogg / flick.ogg   该包自带打击音
```

## 清单

| # | 目录 | 预设名 | 作者 | 视觉特征 | 打击音 |
| --- | --- | --- | --- | --- | --- |
| 01 | `01-frosted-glass` | 毛玻璃 | YN | 磨砂玻璃半透明 + 霓虹描边 + 像素字标 | 0.33 / 0.40 / 0.35s，最短最干净 |
| 02 | `02-pixelcrisis` | 像素危机 | XiKeZaI | 像素描边双色分层，**四类音符均为 1500×1500 方形画布** | 三音均 2.00s，长尾需裁；另有 `ending.mp3` 结算音 |
| 03 | `03-mika` | 未花主题 | 崩坏破碎之境 × White-clove | 角色配色 + 蝴蝶结音符，紫粉渐变 | 0.15 / 0.39 / 0.53s，最干脆 |
| 04 | `04-sakura` | 樱 | XingLuELEC | 粉紫渐变 + 樱花描线 | 0.31 / 0.49 / **2.10s**，flick 长尾需裁 |
| 05 | `05-relics-of-stars` | 星遗物 | narase_KASI | 深空星尘 + 菱形尖刺，打击特效带旋转 | 0.34 / 0.51 / 0.67s，三者最均衡 |

打击音列格式为 tap / drag / flick 时长，均为各包自带（`click.ogg` / `drag.ogg` / `flick.ogg`）。

## 接进引擎时注意三件事

**1. 图集参数每套都不一样，必须读 `info.yml` / `presets.json` 的 `render` 字段，不能写死全局常量。**

| 预设 | hitFx 网格 | holdAtlas | holdAtlasMH | 特殊开关 |
| --- | --- | --- | --- | --- |
| 毛玻璃 | 5×12 | 50×50 | 50×50 | hitFxDuration 1.1 |
| 像素危机 | 5×4 | 30×150 | 30×150 | holdCompact、holdKeepHead |
| 未花 | 20×3 | 140×225 | 140×225 | hideParticles、hitFxScale 0.8 |
| 樱 | 8×8 | 50×50 | 187×187 | — |
| 星遗物 | 8×8 | 70×130 | 70×430 | hitFxRotate、hitFxScale 1.3、holdCompact、hideParticles |

**2. 贴图长宽比不统一。** 毛玻璃/樱/星遗物是长条；像素危机是正方形画布（内部留透明边）。渲染时按贴图自身宽高比缩放，别按固定高度拉伸，否则像素危机会缩成一条细线、长条包会被压扁。

**3. 判定色每套自带**（`colorPerfect` / `colorGood`），已在 `presets.json` 的 `judgeColors` 里转成 `#RRGGBB`。切换预设时判定文字颜色要跟着变，这是风格统一感的关键。

## 版权与分发说明（v0.1.0dev3 更新）

这 5 套都是社区个人作品，版权归各作者所有。自 v0.1.0dev3 起，项目维护者决定将 `assets/presets/` 随仓库与所有 dev 发行包一并分发（不再只是本地使用）；保留 `presets.json` 中的作者、B 站 UID、来源页面与授权提示，不冒用、不改名。

| 预设 | 作者明示 |
| --- | --- |
| 未花主题 | "版权状态：开源"，二创需授权，仅录视频可不 @ |
| 樱 | 二创 / autoplay 录制需获同意 |
| 毛玻璃 | 录视频需 @ 作者 |
| 像素危机、星遗物 | 未明示授权范围 |

- **作者提出异议**：在后续版本中移除对应素材并更新 `assets/NOTICE-来源与许可.md` 与本表。
- **新增预设**：必须记录作者、来源页面与授权提示；不使用 Phigros 官方拆包素材。
- 详细来源与署名见 `presets.json` 与 `assets/NOTICE-来源与许可.md`。
