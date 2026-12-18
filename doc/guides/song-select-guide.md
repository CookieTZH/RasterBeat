# Phigros 风格选歌界面指引

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `src/phigros/`、`src/app/SongSelectPage.cpp`、`src/render/Renderer.hpp`

本文说明 RasterBeat 默认启动的 **Phigros 风格选歌界面**：怎样选曲、切难度、排序、看成绩、听 15 秒预览、开始游玩，以及社区演示曲与成绩文件的边界。逐项像素规格见[Phigros 风格选歌界面规格](../reference/phigros-web-ui-spec.md)；构建与游玩见[主指引](../guide.md)。

## 前置条件

- 已按[主指引](../guide.md)构建并启动 `build\rasterbeat.exe`。
- 首次启动默认进入 Phigros 风格选歌页；想回 Fluent 3 谱面库，点左上返回箭头。
- 本地/备份当前含 **3 首原创演示曲 + 6 首 Phira 社区演示曲 + 官方《Chronologika》IN/HD 验证谱**（共 11 个条目）；公开 Git 仓库不包含社区曲与官方验证谱，克隆后只显示 3 首原创与用户导入的谱面。

## 界面一览

选歌页全屏铺满，不带 Fluent 侧栏；所有容器是 `skewX(-15°)` 平行四边形，文字与曲绘内容保持正放。背景是当前曲绘的全屏高斯模糊，切歌时 0.3s 交叉过渡。

<p align="center">
  <img src="../img/app/app-10-songselect-1440x780.png" alt="Phigros 风格选歌界面 1440×780：左上返回箭头与排序/设置条，左侧半透明黑斜带列出六首社区演示曲（人是猫选中、白色难度块 8 EZ），右侧黄色大曲绘与四难度线性图标，右下曲绘署名、圆形小头像、底部详情条 8 EZ / 10 HD / 12 IN / 13 AT 与 0000000 · 00.00% · NEW，右下开始按钮" width="100%">
</p>

| 区域 | 内容 |
| :--- | :--- |
| 左上返回 | 黑色斜切块 + 右侧白色硬边 + 白色细线左箭头；点击返回 Fluent 谱面库 |
| 排序/设置条 | “排序方式 + 当前模式 + 排序图标”与“设置 + 滑块图标”；排序在 默认 → 难度 → 名称 间循环；设置进入 Fluent 设置页 |
| 玩家条 | 右上角黑色斜切块：玩家名、头像（项目图标）、白底黑字 rks 标签（当前固定 `NULL`）；点击整条或右下圆形小头像折叠/展开名称 |
| 左侧斜带与列表 | 半透明黑斜带贯穿全高；列表显示曲名与当前难度定数，无滚动条；选中行显示近黑底、36px 曲名 + 12px 曲师名、右侧白底黑字难度块 |
| 右侧大曲绘 | 当前曲目的曲绘，内容正放、按平行四边形裁切；缺失时用占位渐变，不白屏 |
| 难度图标行 | 叠在曲绘右侧中部：EZ 空心矩形、HD 实心圆、IN 三条斜线、AT 开口弧；选中项亮青白 + 光晕 + 右下青白锥形光束 |
| 曲绘署名 | 曲绘右下：画师名（宽字距）+ 曲师名，右对齐白字；字段缺失时不显示。为保证亮色曲绘可读，实际实现带柔和深色投影（与原规格“无阴影”的偏差） |
| 圆形小头像 | 曲绘右下外侧的圆形头像（项目图标 + 灰描边）；点击等同点击玩家条 |
| 底部详情条 | 白底四难度格（EZ/HD/IN/AT 定数 + 标签）；选中格高 120% 并换难度色：EZ `#51AF44`、HD `#3173B3`、IN `#BE2D23`、AT `#3A3637`；深色半透明分数区显示 7 位分数、准确率与 `NEW` |
| 开始按钮 | 右下近白平行四边形 + 黑色空心三角 + “开始”；点击后播放 2s 斜切黑幕转场再进入游玩 |
| 首次进入 | 1.5s 黑幕 + 入场过渡；`--screenshot` / 自动化使用 `skipIntro()` 直接到稳态 |

图标行的按钮与底部详情条四格是**同一难度状态的两种入口**：点任意一处，另一处高亮、列表所有行的定数、底部分数与 `NEW` 同步刷新。图标行自绘为四个线性图标，并加了低透明度深色衬底与描边以保证在亮色曲绘上可读；这是相对原规格的观感偏差，详见规格文末“RasterBeat 实现说明”。

## 选曲与联动

1. 启动后默认选中列表第一首（本地为社区曲《人是猫》，公开克隆为《Glass Current》），难度默认 **EZ**。
2. **点击列表行**：选中该曲。曲绘、全屏模糊背景、曲绘署名、列表右侧当前难度定数、底部四格、底部 7 位分数 / 准确率 / `NEW` 同时刷新；预览音频切到该曲。
3. **点击难度图标或底部详情条难度格**：切换 EZ / HD / IN / AT。选中格淡出 0.3s 后新格淡入并高亮；列表**所有行**的数字与底部四格、分数区一起切换。
4. **滚轮**：上下滚动列表；列表不会滚出顶部，不显示滚动条。切换排序后会把滚动位置重置到选中项。
5. **排序**：默认（本地：6 首 Phira 社区曲 +《Chronologika》IN/HD 在前、3 首原创在后；公开克隆：3 首原创）→ 难度（按当前难度的定数从高到低）→ 名称（按曲名字典序）→ 默认。排序后仍保持当前选中的曲目与难度。
6. **点击开始**：预览音频停止；2s 斜切黑幕滑入结束后进入现有游玩页。从选歌页进入时，暂停/结算的返回按钮显示“返回选歌”，返回后保持刚才的曲目与难度，并把本次成绩写入该曲该难度。
7. **返回 / Esc**：返回 Fluent 谱面库（从曲库卡片直接“开始游玩”进入的游玩仍返回曲库）。从 Fluent 侧栏“选歌”可随时回到本页。
8. **点击玩家条 / 小头像**：折叠或展开玩家名（0.3s 过渡）；rks 标签始终保留。

<p align="center">
  <img src="../img/app/app-11-songselect-in.png" alt="已游玩状态：选中 Glass Current、难度 IN（红色格）、分数 0987654、准确率 98.76%、无 NEW；列表所有行的难度数字同步为 IN 定数" width="100%">
</p>

## 难度与成绩

- **四难度定数**：演示曲与社区曲的 `info.txt` 提供 `EZRanking / HDRanking / INRanking / ATRanking`（整数定数，显示取整）；缺失时从 `Level` 的 `IN Lv.N` 回退推导（EZ=N−4、HD=N−2、IN=N、AT=N+1，带上下限保护）。当前社区曲的定数为按 `IN` 推导并写入 `info.txt` 的展示值。
- **分数与准确率**：未游玩显示 `0000000` / `00.00%` / `NEW`；游玩后显示 7 位补零分数、两位小数准确率，无 `NEW`。示例图中的已游玩数据由 `--demo-records` 内存种子提供（不写盘、不覆盖真实成绩），用于验收四种难度与成绩状态。
- **成绩持久化**：真实手玩完成后，非自动演示结果写入 `%APPDATA%\CookieTZH\RasterBeat\records.json`（`--user-dir` 时为该目录下的 `records.json`）；**自动演示不写成绩**。文件按曲目 id + 难度保存 `{played, score, accuracy}`；损坏或缺失时安全回退空记录。
- **重置成绩**：关闭应用后删除 `records.json`（或使用 `--user-dir` 隔离目录）即可回到全部 `NEW`。
- **无记录时的示例**：难度区仍显示全部四格定数；`--demo-records` 仅用于截图/验收，在正常启动时不生效。

> [!WARNING]
>
> 当前一个曲目条目只有**一张可玩谱面**（`chart.json`）。选歌页的 EZ / HD / IN / AT 四难度共用该条目的同一张谱面，成绩按所选难度分别记录；社区 RPE 谱面通常只带一个难度，因此 EZ/HD/AT 不是独立重排谱面。多难度谱面包（一目录多谱面）尚未接入播放映射，见“已知差异”。

## 预览音频

- 选中曲目后自动播放 15 秒循环预览：从 `SliceAudioStart` 开始（旧 3 首为 8.0s；社区曲按原包 `previewStart`，见各自 `info.txt`），循环时 1s 淡出 → 回到起点 → 1s 淡入；首次进入也淡入。
- 切歌时重载并从头开始；打开设置、返回谱面库、点击开始或离开选歌页时停止；音量跟随 **设置 → 音频 → 音乐音量**。
- 音频设备不可用时选歌页仍可正常使用，只是没有预览声；`--screenshot` 与自动化默认禁用预览（`setPreviewEnabled(false)`）。
- 预览使用条目自身的 `audio.mp3` / `audio.ogg` 解码播放；不额外下载或缓存预览文件。

## 社区演示曲（本地 / 备份，不在公开仓库）

本地与 U 盘备份额外包含 6 首来自 **Phira 社区**的演示曲与 2 张官方 Phigros《Chronologika（天文钟）》验证谱，放在 `assets/charts/community-*`（共 8 个目录，已 `.gitignore`，公开 Git 与发布包不跟踪）；它们排在列表最前、默认首曲为《人是猫》。公开克隆没有这些目录，因此只显示 3 首原创演示曲（`glass-current`、`neon-raster`、`signal-horizon`）与你的导入曲。

| 目录 | 曲目 | 曲师 | 谱师 | 曲绘 | EZ/HD/IN/AT | 谱面格式 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| `community-01-renshimao` | 人是猫 | 张卡斯 feat.洛天依 | 芣苢子 feat.fuyi | 张卡斯 | 8 / 10 / 12 / 13 | RPE 1.7 |
| `community-02-little-explorer` | little explorer | 天門/原田ひとみ | CatGames Says Good Night To Sion | ちこたむ/KIMちー | 10 / 12 / 14 / 15 | RPE 1.4 |
| `community-03-city-of-ashes` | City of Ashes | RAI | 星幕_黧 | UK | 11 / 13 / 15 / 16 | RPE 1.0.5 |
| `community-04-babaroque` | Babaroque (Original Mix) | cYsmix | 清水QR | Eric Dagley | 10 / 12 / 14 / 15 | RPE 1.1.3 |
| `community-05-goodworld` | GOODWORLD | EBIMAYO | 我 | EBIMAYO | 11 / 13 / 15 / 16 | RPE 1.1.3 |
| `community-06-chronostasis-2021` | Chronostasis 2021 | 黒皇帝 | [Clock - Pixel] | 黒皇帝 | 12 / 14 / 16 / 16 | 官方 v3 |
| `community-07-chronologika` | Chronologika（天文钟） | Hundotte | Ctymax vs. Barbarianerman | 幽灵星 | IN 13（官方定数 13.9；EZ/HD 展示回退） | 官方 v3 |
| `community-08-chronologika-hd` | Chronologika（天文钟）HD | Hundotte | XMT小咩兔 | 幽灵星 | HD 9（官方定数 9.8；EZ/IN/AT 展示回退） | 官方 v3 |

- **来源**：`community-01..06` 来自 Phira 社区页面 `https://phira.moe/chart/<id>` / API `https://phira.5wyxi.com/chart/<id>`（2026-12-17 抓取）；每首的 chart id、上传者、标签、评分、原包 URL 与修改说明见各自目录的 `SOURCE.md`。`community-07/08` 为官方 Phigros《Chronologika（天文钟）》IN/HD 谱面与曲绘，取自 `7aGiven/Phigros_Resource` 整理仓库（2026-12-18 加入，本地验证用）。
- **版权**：6 首 Phira 社区曲为社区用户上传的第三方作品，2 张《Chronologika》为官方 Phigros 谱面/曲绘；均**未获再分发许可**，仅随本地工作区与 U 盘备份保留，不进入公开 Git 仓库、不随安装包发布。社区曲版权归原作者所有，官方谱面/曲绘版权归 Pigeon Games 所有；对外发布前需逐首取得授权或删除替换。详见[素材来源与许可](../../assets/NOTICE-来源与许可.md)。
- **格式**：6 首 Phira 社区曲均可被当前解析器加载（RPE 1.0.5–1.7 与官方 v3）；`little-explorer` 的谱面 JSON 约 35MB、含 81 条判定线，首次扫描约 1–3s；`GOODWORLD` 音频为 OGG，其余社区曲为 MP3；`Babaroque` 曲绘为 PNG，其余为 JPG。`Chronologika` IN/HD 为官方 v3 格式（IN 776 音符 / 858 判定点、约 1.36MB 谱面；HD 456 音符 / 469 判定点、约 1.61MB；音频 OGG、曲绘 PNG），用于高难与复杂谱面稳定性验证。
- **替换**：若删除 `assets/charts/community-*`，选歌页自动回到 3 首原创；公开 clone 与删除社区目录后的本地行为一致。

## 命令行与截图

在仓库根目录执行；`--page select` 等价于 `--page phigros`，默认页本来就是选歌页。截图使用隔离的 `--user-dir build\screenshot_user`，避免显示或写入真实用户目录。

```powershell
# 1440×780 默认选歌页（9 条目阶段：社区 6 首 + 原创 3 首；首曲 EZ / NEW）
# 注：12-18 起本地验证库另含《Chronologika》IN/HD（共 11 条目），截图未重拍
.\build\rasterbeat.exe --page select --width 1440 --height 780 --user-dir build\screenshot_user --screenshot build\screenshots\app-10-songselect-1440x780.png

# 指定曲目 / 难度 / 排序；--demo-records 只在内存 seed 演示成绩
.\build\rasterbeat.exe --page select --width 1440 --height 780 --song "Glass Current" --difficulty in --demo-records --user-dir build\screenshot_user --screenshot build\screenshots\app-11-songselect-in.png
.\build\rasterbeat.exe --page select --width 1440 --height 780 --song "Glass Current" --difficulty ez --demo-records --user-dir build\screenshot_user --screenshot build\screenshots\app-12-songselect-ez-played.png
.\build\rasterbeat.exe --page select --width 1440 --height 780 --sort name --difficulty at --user-dir build\screenshot_user --screenshot build\screenshots\app-14-songselect-sort-name.png

# 1280×800 默认窗口响应式
.\build\rasterbeat.exe --page select --width 1280 --height 800 --user-dir build\screenshot_user --screenshot build\screenshots\app-13-songselect-1280x800.png
```

批量重拍全部界面（旧 Fluent 页 + 选歌页 + 资源包皮肤图）：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\capture_screenshots.ps1 -Pack relics-of-stars
```

成功标志：每条命令退出码 0、PNG 生成且 `--log` 文件含 `[screenshot] OK`；`--page select` 日志应有 `[select] screen init: ready=1 songs=... selected=...`。`--screenshot` 模式自动跳过入场黑幕并禁用预览音频；`--song` 支持标题子串（如 `人是猫`）或 id，`--difficulty` 接受 `ez|hd|in|at`，`--sort` 接受 `default|difficulty|name`。

<p align="center">
  <img src="../img/app/app-13-songselect-1280x800.png" alt="默认 1280×800 窗口下的选歌页：右侧曲绘、底部详情条与开始按钮随高度缩放，左侧列表显示 8 整行（人是猫到 Neon Raster），Signal Horizon 滚动出现，无重叠/无半行" width="90%">
</p>

## 与规格的已知差异

- **素材**：未引入原站/官方素材——返回、排序、设置、开始、四难度图标与光束全部由 Renderer 自绘；曲绘为各曲原图；头像用项目图标；字体用系统 Segoe UI / Microsoft YaHei（未打包 Exo / 思源黑体 / Saira）。若后续要更贴近原站字体/图标，可按规格 §10 清单集中替换。
- **可读性微调**：难度图标加低 alpha 深色衬底/描边与更强光束；曲绘署名加柔和深色投影；右侧曲绘轻微压暗（约 0.1）以便亮色封面上图标与文字可读。均已在规格文末记录。
- **图标顺序语义**：实现取 EZ=空心矩形、HD=实心圆、IN=三斜线、AT=开口弧，选中项高亮；原规格截图观察与“EZ→HD→IN→AT”存在一处描述性矛盾，以实现约定为准。
- **播放映射**：一个曲目条目只有一张可玩谱面，四个难度共用；不生成 EZ/HD/AT 独立谱面。
- **交互**：桌面鼠标点击 + 滚轮；触摸滑动/点击未在本轮实现（鼠标指针路径可用）；无开始点击音效；玩家名固定 `CookieTZH`、rks 固定 `NULL`；无账户/在线排行。1440×780 与 1280×800 默认显示 8 整行（Signal Horizon 滚动出现），1920×1080 9 行全显；行不完整可见时不绘制也不可点，避免半行裁切。
- **自动化覆盖范围**：选歌屏的点击、难度联动、2s 转场与 Play 动作由 `phigros_select_smoke`（296 checks）覆盖；App 层的记录写入、返回选歌、预览恢复/停止、自动演示不写记录由 `--select-flow-test` 覆盖（非自动演示实测得分 0113333 / 11.33%）。**没有**把“真实鼠标点击开始→2s 转场→App 进入游玩”串成单一自动化 E2E；进入游戏后的手动游玩与暂停/结算返回选歌仍建议亲手过一遍。
- **素材边界**：社区演示曲、官方《Chronologika》验证谱与截图中的社区曲画面仅本地/备份；公开仓库与发布包不含对应音频、曲绘与谱面。Phira 线（`src/phi/`、`doc/reference/phira-ui-spec.md`）与本页无关，全站替换属下一阶段，见[UI 大调整方案](../dev/ui-overhaul-plan.md)。

## 做完之后检查

- [ ] 启动默认进入选歌页，左侧 6 首 Phira 社区曲 + 2 张《Chronologika》验证谱在前（本地共 11 条目）或 3 首原创（公开 clone），首曲选中且底部 `0000000` / `00.00%` / `NEW`。
- [ ] 点击行切换曲目：曲绘、模糊背景、署名、四难度定数、分数、预览音频同步更新。
- [ ] 点底部难度格或图标行：两处高亮同步，列表所有行数字刷新；EZ 绿 / HD 蓝 / IN 红 / AT 深灰选中态正确。
- [ ] 点击玩家条或小头像折叠/展开名称；排序在 默认/难度/名称 间循环且列表重排。
- [ ] 点击开始：预览停止 → 2s 黑幕转场 → 进入游玩；从选歌进入的暂停/结算返回按钮显示“返回选歌”；回来后成绩/`NEW` 更新。
- [ ] 手玩一局后 `records.json` 出现对应曲目/难度记录；自动演示不写记录；重启后记录仍在。
- [ ] 返回箭头回 Fluent 谱面库，设置进入 Fluent 设置；侧栏“选歌”回选歌页；`--page library/settings/about/game` 旧行为不变。
- [ ] `ctest --test-dir build --output-on-failure` 全部通过（含 `phigros_select_smoke`）；1440×780 与 1280×800 截图无重叠/无关键裁切。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-17 | v0.1.0-dev.2 | 首版；默认选歌页、四难度/排序/成绩/预览/转场、社区曲与差异说明 | lead |
| 2026-12-18 | v0.1.0dev3 | 并入修复批次（Hold 判定/暂停、音频、渲染、资源包/曲库安全）；版本头与文档地图同步 | lead |
| 2026-12-18 | v0.1.0dev3 | 本地验证库加入官方《Chronologika》IN/HD（本地 11 条目；截图仍为 9 条目阶段）；补社区曲/官方谱边界说明 | lead |

## 相关文档

- [主指引](../guide.md)
- [Phigros 风格选歌界面规格](../reference/phigros-web-ui-spec.md)
- [素材来源与许可](../../assets/NOTICE-来源与许可.md)
- [架构概览](../dev/architecture.md)
- [备份与恢复](../dev/backup.md)
