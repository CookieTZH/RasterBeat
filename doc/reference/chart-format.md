# RasterBeat 谱面格式参考

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `src/chart/Chart.cpp`、`src/chart/Library.cpp`

本文列出当前构建能读取的谱面来源、字段映射、时间与坐标语义，以及导入曲库时的选择规则；不讲导入按钮与游玩步骤，操作见[主指引](../guide.md)。

## 概览

RasterBeat 把不同来源的谱面统一成 `Chart` 模型：判定线、曲线事件、音符与计算后的 `floorPosition`。当前构建支持官方 Phigros 格式与 RPE / `.pez` 社区格式。

| 来源 | 识别方式 | 当前支持 |
| :--- | :--- | :--- |
| 官方 Phigros v3 | `formatVersion: 3` 或 `judgeLineList` + `notesAbove` / `notesBelow` | 完整读取 |
| 官方 Phigros v1 | `formatVersion: 1`，move 事件为打包整数 | 完整读取 |
| RPE / `.pez` | `META`、`BPMList` 或每线 `eventLayers` | 常见子集，见下 |
| Kipphi KPA | `eventNodeSequences`、`version` + `info` | 仅识别并报不支持 |
| PEC（`.pec`） | 纯文本 `bp` / `n1` 行 | 不支持 |

`.pez` 与 `.zip` 只是外壳；解包后按其中的 `chart.json` 内容判断格式，不依赖扩展名。

---

## 统一时间与坐标

所有时间进入 `Chart` 后都以**秒**表示；`Note.time`、`JudgeLine` 事件时间与 `Chart.offset` 已经合并到同一时间轴。

| 量 | 公式 / 映射 | 说明 |
| :--- | :--- | :--- |
| 官方时间 | `seconds = ticks × 1.875 / bpm` | 1 tick = 1/32 拍；`bpm` 取所在判定线的 `bpm` |
| 官方 `offset` | 加到音符与事件时间 | 单位秒；`floorPosition` 在加过 offset 的时间轴上从 0 积分 |
| RPE `META.offset` | 加到音符与事件时间 | 单位毫秒，先除 1000 |
| 判定线 X | 屏幕中心偏移：`xNorm = 0.5 + moveX` | `moveX` 已归一化到 `[-0.5, 0.5]` 屏宽 |
| 判定线 Y | 屏幕中心偏移：`yNorm = 0.5 - moveY` | `moveY` 已归一化到 `[-0.5, 0.5]` 屏高，正值向上 |
| 音符 X | `u = positionX × 0.05625 × 舞台宽` | `positionX` 为 Phigros 归一化轨道单位 |
| 音符纵向 | `d = (note.floorPosition - line.floorAt(t)) × note.speed × 0.6 × 舞台高` | 正值在判定线上方；下方音符取负 |
| 旋转 | 屏幕顺时针为正 | 官方旋转事件取负归一；RPE 保留原值 |
| 判定线 alpha | 夹到 `0..1` | 官方兼容 `0..1` 与 `0..255`；RPE 一律 `/255` |

`floorPosition` 是判定线速度事件对时间的积分：默认速度为 `1.0`；没有事件覆盖的时间段保持前一个值；后开始的事件在其开始处接管，被截断的旧事件按子区间归一化；官方 `endTime ≥ 900000 ticks`、RPE 结束时间 `≥ 36000 s` 视为无限。命中时刻恒有 `note.floorPosition == line.floorAt(note.time)`。

```text
音符相对判定线的位置（判定线局部坐标）：
  u = positionX × 0.05625 × stageWidth
  v = (floorPosition - line.floorAt(t)) × speed × 0.6 × stageHeight
  判定线上方音符 v 取正，下方音符 v 取负
  world = center + (u·cosθ + v·sinθ, u·sinθ − v·cosθ)   # θ 为顺时针弧度
```

> [!WARNING]
>
> `Chart::contentEnd` 是**可玩音符内容**的最晚结束时间（真实音符与可见 fake）；仅当完全没有音符内容时才回退到有限事件结束。无音频谱面的曲库时长使用 `contentEnd`，有音频时使用音频时长。

---

## 官方 Phigros 格式

支持 `formatVersion` 为 1 或 3 的文件。未知版本按 v3 语义读取。

| 字段 | 类型 | 默认值 | 说明 |
| :--- | :--- | :--- | :--- |
| `formatVersion` | `int` | `3` | 1 或 3；1 启用打包 move 事件 |
| `offset` | `double` | `0` | 秒，加到所有音符与事件时间 |
| `judgeLineList[]` | `array` | 必填 | 判定线列表；为空时报“no judge lines” |
| `bpm` | `double` | `120` | 行内 BPM，用于该线所有 tick 时间换算 |
| `notesAbove[]` / `notesBelow[]` | `array` | 空 | 判定线上方 / 下方音符 |
| `notes[]` | `array` | 空 | 合并写法；用 `above`（1 上方，0/2 下方）区分 |
| `judgeLineMoveEvents[]` | `array` | 空 | `startTime/endTime/start/end/start2/end2` |
| `judgeLineRotateEvents[]` | `array` | 空 | `start` / `end` 角度；取负归一 |
| `judgeLineAlphaEvents[]` / `judgeLineDisappearEvents[]` | `array` | 空 | 优先 `Alpha`，否则 `Disappear`；`start` / `end` 为 alpha |
| `speedEvents[]` | `array` | 空 | `startTime/endTime/value/endValue`；缺省速度 1 |

**官方音符字段：** `type`（1 Tap、2 Drag、3 Hold、4 Flick）、`time`（tick）、`holdTime`（tick，仅 Hold）、`positionX`、`speed`（默认 1）、`isFake` / `fake`、`alpha`、`size` / `xScale`、`yOffset`。未知类型跳过，不中断整张谱。

**v1 打包 move：** `start` / `end` 为整数：`x = floor(raw / 1000) / 880 − 0.5`，`y = (raw mod 1000) / 520 − 0.5`；负数按 C++ 截断取模语义处理。

```json
{
  "formatVersion": 3,
  "offset": 0,
  "judgeLineList": [
    {
      "bpm": 120.0,
      "notesAbove": [
        { "type": 1, "time": 32, "holdTime": 0, "positionX": 0, "speed": 1 },
        { "type": 3, "time": 64, "holdTime": 64, "positionX": 0.5, "speed": 1 }
      ],
      "notesBelow": [],
      "speedEvents": [{ "startTime": 0, "endTime": 100000, "value": 1.0, "endValue": 1.0 }],
      "judgeLineMoveEvents": [{ "startTime": 0, "endTime": 100000, "start": 0.5, "end": 0.5, "start2": 0.5, "end2": 0.5 }],
      "judgeLineRotateEvents": [{ "startTime": 0, "endTime": 100000, "start": 0, "end": 0 }],
      "judgeLineDisappearEvents": [{ "startTime": 0, "endTime": 100000, "start": 1, "end": 1 }]
    }
  ]
}
```

---

## RPE / `.pez` 格式

顶层含 `META`、`BPMList` 或判定线 `eventLayers` 时按 RPE 解析。当前实现覆盖社区常见字段子集，不追求完整 RPE 语义。

| 字段 | 说明 |
| :--- | :--- |
| `META` | `name`、`composer`、`charter`、`illustrator`、`level`、`offset`（毫秒）、`RPEVersion`、`song`、`background` |
| `BPMList[]` | `startTime`（`[整数, 分子, 分母]` 或数字）与 `bpm`；按拍积分成秒 |
| `judgeLineList[].bpmfactor` | 事件、音符、长按的 beat 先乘该因子，再过 `BPMList` |
| `eventLayers[]` | 每轨取第一个非空层：`moveXEvents`、`moveYEvents`、`rotateEvents`、`alphaEvents`、`speedEvents`；层都为空时回退判定线级 |
| `notes[]` | 用 `above` 区分上下；若没有非空 `notes`，回退 `notesAbove` / `notesBelow` |
| `type` | RPE 映射：1 Tap、2 Hold、3 Flick、4 Drag |
| `above` | 1 上方；2 或 0 下方 |
| `startTime` / `endTime` / `holdTime` | 拍；`[整数, 分子, 分母]` 或数字 |
| `positionX` | 版本 < 200 时 `/75.375`；≥ 200 时 `/75.9375` |
| `speed` | 音符速度；判定线速度事件值 `/4.5` 归一 |
| `alpha` | 约定 0..255，一律 `/255`；缺失按 1.0 |
| `moveX` / `moveY` | 分别 `/1350`、`/900`；默认 0（居中） |
| `bezier` / `bezierPoints` | `bezier: 1` 时用四点三次贝塞尔作缓动；忽略 `easingLeft/Right` |
| `easingLeft` / `easingRight` | 截取缓动子区间并归一化；右 ≤ 左时回退 0..1 |

**RPE 缓动编号：** 1 线性；2–29 与 101 如下表；未知编号或名称回退线性。缓动公式取自社区通行定义，名称也接受 `outSine`、`inOutQuad` 等写法。

| 编号 | 曲线 | 编号 | 曲线 |
| :--- | :--- | :--- | :--- |
| 1 | linear | 16 | outExpo |
| 2 | outSine | 17 | inExpo |
| 3 | inSine | 18 | outCirc |
| 4 | outQuad | 19 | inCirc |
| 5 | inQuad | 20 | outBack |
| 6 | inOutSine | 21 | inBack |
| 7 | inOutQuad | 22 | inOutCirc |
| 8 | outCubic | 23 | inOutBack |
| 9 | inCubic | 24 | outElastic |
| 10 | outQuart | 25 | inElastic |
| 11 | inQuart | 26 | outBounce |
| 12 | inOutCubic | 27 | inBounce |
| 13 | inOutQuart | 28 | inOutBounce |
| 14 | outQuint | 29 | inOutElastic |
| 15 | inQuint | 101 | inOutExpo |

> [!NOTE]
>
> RPE 的“多层事件叠加”未实现：每个轨道只采用第一个非空层。`easingType: 102`（inOutQuint）按未知回退线性；`visibleTime` 未建模；`yOffset` 读入 `Note` 但不改变绘制；零时长或负时长 Hold 会退化为 Drag。

---

## 曲库包与元数据

一个可导入的谱面包是一个目录，或包含该目录的 `.pez` / `.zip`。扫描与导入规则如下。

1. **找包：** 扫描用户曲库与随程序附带的 `assets/charts`；跳过隐藏目录、`.importing*`、`__MACOSX` 与符号链接；损坏目录记入 `scanIssues`，不阻断其他谱面。
2. **选主谱面：** 优先 `info` 里的 `chartHint`，其次 `chart.json` / `Chart.json`，再选第一个能成功解析的 `.json`；`extra.json` 等非谱面 JSON 被忽略。
3. **合并元数据：** 谱面内嵌元数据（RPE `META`、部分官方根字段）优先，缺失字段用 `info.txt` / `info.yml` 补齐，最后回退目录名。
4. **选音频：** `info` 的 `audio` / `music` / `song` 等键提示，否则在包内找 `.ogg`、`.mp3`、`.wav`、`.flac`。缺失或不可解码时仍可导入，但 `audioDurationKnown=false`，详情页禁用开始按钮。
5. **选插图：** `info` 的 `background` / `image` / `illustration` 等提示，否则找 `.png`、`.jpg`、`.jpeg`、`.bmp`；`.gif` 只记录路径，不保证解码。

`info.txt` / `info.yml` 都按 `key: value` 读取，支持 UTF-8 BOM、中英文键名、引号、`#` 注释、全角冒号与 `=` 兜底。常见键见下表。

| 键 | 作用 | 备注 |
| :--- | :--- | :--- |
| `Name` / `Title` / `Song` | 曲名 | `Song` 在无扩展名且曲名未填时作为标题 |
| `Composer` / `Artist` | 曲师 | 优先于 `Song` 作为音频提示的歧义处理 |
| `Illustrator` | 画师 | `Illustration` 指向图片文件时作为图片提示 |
| `Charter` | 谱师 | 不接受裸 `Chart` 键作为谱师，避免与谱面文件名混淆 |
| `Level` / `Difficulty` | 等级 | 从文本中提取首个有效数字作为难度值 |
| `Audio` / `MusicFile` / `AudioFile` | 音频提示 | 相对包内路径 |
| `Background` / `Image` / `Cover` | 插图提示 | 仅接受图片扩展名 |
| `Chart` / `ChartFile` | 主谱面提示 | 仅接受 `.json` / `.pec` 扩展名 |

**`.pez` / `.zip` 安全限制：** 单文件默认上限 256 MiB，总解压默认上限 1 GiB，条目上限 4096；拒绝绝对路径、盘符、`..` 路径穿越、空名与控制字符；校验 CRC。导入先写入 `.importing-*` 临时目录，验证成功后改名为唯一目录；失败自动清理，不覆盖已有谱面，不污染曲库。

### 选歌页扩展元数据

Phigros 风格选歌页（`src/phigros/Catalog.*`）在 `info.txt` / `info.yml` 中额外识别以下键；普通曲库/游玩不需要它们，缺失时自动回退。

| 键 | 作用 | 缺省 / 回退 |
| :--- | :--- | :--- |
| `EZRanking` / `HDRanking` / `INRanking` / `ATRanking` | 读取与该谱面实际难度匹配的定数（可带小数；显示向下取整） | 原始 `info.yml` 的 `difficulty` 优先；没有匹配的 `Ranking` 时回退到 `Level` 数字、谱面 `META.difficulty` 或 1；不派生其他难度 |
| `SliceAudioStart` | 15 秒预览起点（秒） | 0.0；越界/过短时由预览窗口钳制 |
| `Illustrator` | 曲绘署名第一行（画师） | 缺失则不显示该行；`Composer`/`Artist` 为第二行 |
| `Artist` / `Composer` / `Charter` / `Level` / `Name` | 曲师/谱师/等级/曲名 | 与曲库元数据共用 |

选歌模块按 `LibraryEntry` 生成曲目；`SongItem.id` 为 LibraryEntry id 去掉 `bundled:` / `user:` 前缀。`info.txt` 与 `info.yml` 同时存在时以 `info.txt` 后写/`info.yml` 补充的容错规则合并（键名大小写、空格、`_`/`-` 不敏感）。实际 6 首社区演示曲的字段与回退值见各自 `info.txt` / `SOURCE.md`。

**MP3 时长探测：** 带大 ID3v2 标签（内嵌封面等）的 MP3 会先跳过标签再探测首帧；`city-of-ashes`、`babaroque` 等因此得到真实时长并标记 `audioDurationKnown=1`，不会回退为 `contentEnd`。若首帧仍超出探测窗口，则回退为 `contentEnd` 并标记未知。

---

## 当前边界

| 情况 | 当前行为 |
| :--- | :--- |
| Kipphi KPA | 识别后返回“不支持”错误，不尝试解析 |
| PEC `.pec` | 不支持；`info` 中的 `.pec` 提示也会被忽略。Phira 社区中 `#6156 为了你唱下去`、`#12599 Hemisphere`、`#373 Apollo` 的谱面包实测为 PEC 文本格式，因此未收录为演示曲 |
| RPE 多层事件 | 每轨只取第一个非空层，不累加 |
| RPE `visibleTime`、`yOffset` 绘制 | 未建模 / 仅读入 |
| RPE easing 102 | 未知缓动回退线性 |
| 图片 `.webp` / `.gif` | 不作为插图候选（`.gif` 仅记录路径） |
| 音频 `.m4a` / `.aac` | 不作为候选；支持 WAV、MP3、OGG Vorbis、FLAC |
| 多谱面文件夹 | 一个 `.pez` 或文件夹只导入一首；包内嵌套恰好一个有效谱面时自动定位 |
| 超大坐标 / 速度 | 限制在 ±1000 内，避免异常谱面导致几何溢出 |
| 音符哨兵 | 官方 `time ≥ 1e6 s` 视为哨兵 fake；事件结束达到哨兵时按无限处理 |

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；记录官方 v1/v3、RPE/PEZ、曲库与边界 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 增选歌扩展元数据、MP3 ID3 探测、Phira 社区演示曲实测格式与 PEC 未收录说明 | lead |
| 2026-12-18 | v0.1.0dev3 | 修复批次：MP3 大 ID3 标签/OGG 尾页探测、Windows 保留设备名/大小写重名/穿越路径拒绝与导入安全 | lead |

## 相关文档

- [主指引](../guide.md)：构建、导入与游玩
- [选歌界面指引](../guides/song-select-guide.md)：实际难度、预览与成绩
- [架构概览](../dev/architecture.md)：谱面模型如何进入判定与渲染
- [资源包指南](../guides/resource-pack-guide.md)：社区贴图与打击音
- [素材来源与许可](../../assets/NOTICE-来源与许可.md)：谱面与素材版权说明
