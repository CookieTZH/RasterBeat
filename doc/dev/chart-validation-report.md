# 谱面验证报告：Chronologika（天文钟）· 社区《人是猫》· 内置对照 · 社区演示曲批次（§10）

- 日期：2026-12-18（13:00–14:05，UTC+8）；§1–§9 = D: 旧工作区 dev.2 批次（13:00–13:36），§10 = `C:\rb_merge` 合并后新 exe 批次（13:40–14:05）
- 验证人：charts（subagent），由 lead 派发 task-1
- 二进制：`build_agent\rasterbeat.exe`，2,869,736 B，SHA-256 `68b4e4230ca65fcf2e69a566e76909180f7cac95029b9b3dac154a68714e310e`（当前修复批次，验证期间未重建/未替换；`--version` = `rasterbeat 0.1.0dev3`）；§10 使用合并后仓库 `C:\rb_merge\build\rasterbeat.exe`，3,222,401 B，2026-12-18 13:40:03，`--version` = `rasterbeat 0.1.0dev3`（含选歌页/谱面库/PEZ 导入等新功能；未重建）
- 隔离用户目录：`build\chart_validation\user`（`--user-dir`；初始 `settings.json existed=no`，全部运行与内置 3 首共用该隔离目录）
- 原始日志：`build\chart_validation\`（未提交进版本库的临时产物，本报告即其摘要）

## 0. 结论摘要

| 谱面 | 来源格式 | 独立统计 notes / 判定点 | autoplay 结果 | 结论 |
|---|---|---|---|---|
| Chronologika / 天文钟（IN Lv.13） | 官方 Phigros v3 | 776 / 858（776 + 82 Hold 尾） | notes=776 judgements=858 contentEnd=132.000000 audio=134.651083 P=858 G=0 B=0 M=0 maxCombo=858/858 AP=1 FC=1 fallback=0，score=1000000 | **PASS** |
| Chronologika / 天文钟（HD Lv.9） | 官方 Phigros v3 | 456 / 469（456 + 13 Hold 尾） | notes=456 judgements=469 contentEnd=126.666667 audio=134.651083 P=469 maxCombo=469/469 AP=1 FC=1 fallback=0，score=1000000 | **PASS** |
| 人是猫（IN Lv.12，Phira #63591） | 社区 RPE 1.7 / PEZ | 578 / 642（578 + 64 Hold 尾） | notes=578 judgements=642 contentEnd=132.212865 audio=132.771708 P=642 maxCombo=642/642 AP=1 FC=1 fallback=0，score=1000000 | **PASS** |
| 内置 Neon Raster（IN Lv.11） | 内置 Phigros | 141 / 150 | notes=141 judgements=150 contentEnd=33.75 audio=36.0 P=150 maxCombo=150/150 AP=1 FC=1 fallback=0 | **PASS** |
| 内置 Glass Current（IN Lv.12） | 内置 Phigros | 175 / 187 | notes=175 judgements=187 contentEnd=34.285714 audio=36.0 P=187 maxCombo=187/187 AP=1 FC=1 fallback=0 | **PASS** |
| 内置 Signal Horizon（IN Lv.14） | 内置 Phigros | 192 / 201 | notes=192 judgements=201 contentEnd=33.0 audio=36.0 P=201 maxCombo=201/201 AP=1 FC=1 fallback=0 | **PASS** |

- 6 次 `--autoplay-run` 全部 `PASS`、`AP=1 FC=1 fallback=0`、退出码 0；`judgements == 独立统计判定点`、`notes == 独立统计 note 数` 逐项一致，无解析警告、无曲库扫描 issue。
- 共查看 22 张 PNG（IN 8 张时间点 + 暂停 + 结算、HD 5 张、人是猫 6 张、曲库 1 张）：无崩溃、无黑屏、无缺贴图/错位/旧帧残留；HUD 分数与 `floor(1,000,000 × 已判定/总判定点)` 自洽，与日志时间点一致。
- 未发现阻塞级/回归级缺陷。观察项 5 条（见 §7）：RPE 速度 5000→clamp 1000 与 0/负速度的视觉表现（52.9 空台、88.5 压缩长条，属已文档化映射，Phira 实机视觉未对照）、`--chart` 含空格标题需加引号、截图并发时极慢（环境/CI 注意项）、`--pack`/`--import` 未在本轮实测、MP3 时长估计跨次浮动 ~35 ms。
- 对照当前修复批次：**按预期工作**（Hold 尾计入且结算 AP/FC、暂停弹层、贴图、曲库/资源包扫描、OGG/MP3 音频无 fallback、结算弹层与 HUD 自洽）；`--pack` 切换与交互式暂停恢复/`--import` 导入流程未覆盖（§8）。
- **补充（§10，`C:\rb_merge` 合并后新 exe，社区演示曲批次）**：6 首 Phira 社区曲（#63591 人是猫、#15639 little explorer、#6278 City of Ashes、#308 Babaroque、#64 GOODWORLD、#229 Chronostasis 2021）+ Chronologika IN/HD 整理为 `community-01..08-*` 共 8 个条目；新 exe `[library] 11 entries, 0 issues`；8/8 `--autoplay-run` **PASS**（AP=1 FC=1 fallback=0，退出码 0）；`notes`/`judgements` 与独立统计逐项一致（含 03 的 6 个 fake 音符按语义排除）；选歌页/谱面库 4 张 + 新 exe 游玩/结算抽查 3 张截图正常。详见 §10。
- 验证边界：本轮未重新验证交互式暂停恢复、`--pack` 切换、`--import` 导入（`--import` 仍为最大未覆盖项）；未对照 Phira 实机渲染；新 exe 未重拍 Chronologika IN/HD 的游戏截图（沿用旧 exe §5）。

## 1. 夹具与来源

### 1.1 Chronologika / 天文钟（官方 Phigros）

仓库 `7aGiven/Phigros_Resource`（GitHub API 可用；`raw.githubusercontent.com` 未依赖；下载均走 `api.github.com` + `Accept: application/vnd.github.raw`）。

> 路径更正：`chart` 分支根目录直接是 `Chronologika.Hundotte.0/`（目录内为 `IN.json/HD.json/EZ.json`），**不是** `chart/Chronologika.Hundotte.0/`；`contents/chart/...?ref=chart` 返回 404 是路径探测，不代表数据缺失。任务书里的 `chart/...` 是分支根下目录的误读。

| 文件 | 来源 URL（branch） | 大小 (B) | 完整性 |
|---|---|---|---|
| IN 谱面 | `https://api.github.com/repos/7aGiven/Phigros_Resource/contents/Chronologika.Hundotte.0/IN.json?ref=chart` | 1,355,822 | blob `425cda585b1f591603cffd0148758c9f3474d7c9`；本地 SHA-256 `4d1fc361a93e6dd1e99353772ab0a05a04bedac0aa3bd1cd6c6e478653436a8c` |
| HD 谱面 | `.../contents/Chronologika.Hundotte.0/HD.json?ref=chart` | 1,607,313 | blob `bed3ed8ee9663979755c3989c8d47c1802f7b02c`；本地 SHA-256 `4046ea688673ef97b07b5640e283729274ea714791107417237e2eb71f52b54a` |
| 音频 | `.../contents/Chronologika.Hundotte.ogg?ref=music` | 3,953,070 | blob `f562567193ffd4b0c4dd59ae08e6f2f674df00a6`；本地 SHA-256 `1f38111d099847a15c3f2c24c2bd6c031b0970837697208e02354253cfacbaa4` |
| 曲绘 | `.../contents/Chronologika.Hundotte.png?ref=illustration` | 2,938,760 | blob `af4913a5c6eddc23a0c545e8f4d07bac6d67532b`；本地 SHA-256 `e1ac2d1ffde81f16a06f4ff8427b4ac0fbd6f051b0ba392bbc43ba5f4f68766a` |
| 元信息参考 | `info.tsv`（info 分支）、`difficulty.tsv`（difficulty 分支） | — | blob `366e3c483190e2e1a79385382d43387ddf364002` / `076a8a8100a7180771bd24d826f9c629b374920c` |

- 查询时分支 head（13:03，`/git/ref/heads/<branch>`）：`chart` = `f4540e2070bf2424218d473a0352f6f717ceba70`；`music` = `999b8bd67de61bf371432253a71a79dbf51db1e4`；`illustration` = `73148e273eeaccca2bbd4550b5a375a69e46fb8b`。文件内容在 12:52 前后下载；`chart` head 在 13:03 未变。
- 已知限制：匿名 GitHub API 在 13:03:59 触发 `403 rate limit exceeded`（60 次/小时），因此未能对 `chart` 分支 head 提交与下载字节做逐字节复核；IN/HD 的 blob SHA 取自 12:52 的 `contents/Chronologika.Hundotte.0?ref=chart` 列表，blob→本地内容哈希已在本机核对。
- 未下载 EZ（任务只要求 IN/HD；EZ.json 1,355,822? 实际列表 572,396 B，blob `ec3bb1513b0c59ddb5e212b6ab1b7ce36d3b49c9`），留作后续。

夹具（`tests\media\community\`）：

- `chronologika-in\`：`info.txt`（177 B，SHA-256 `a5146d91…`）、`chart.json`（1,355,822）、`audio.ogg`（3,953,070）、`cover.png`（2,938,760）
- `chronologika-hd\`：`info.txt`（163 B，SHA-256 `3e39aa86…`）、`chart.json`（1,607,313）、`audio.ogg`（与 IN 同字节）、`cover.png`（与 IN 同字节）
- 运行副本：`build\chart_validation\user\charts\chronologika-in\`、`...\chronologika-hd\`（与夹具同内容，供 `--user-dir` 扫描；`build\chart_validation\user\` 为临时目录，不入库）
- `info.txt` 字段（参考 `assets\charts\neon-raster\info.txt`）：
  - IN：`Name: Chronologika / 天文钟` · `Composer: Hundotte` · `Illustrator: 幽灵星` · `Charter: Ctymax vs. Barbarianerman` · `Level: IN Lv.13` · `Audio: audio.ogg` · `Image: cover.png` · `Chart: chart.json`
  - HD：同上，`Charter: XMT小咩兔`、`Level: HD Lv.9`
  - 曲名同时带英文/中文（与官方曲名 "Chronologika / 天文钟" 一致），便于 `--chart "Chronologika"` 或 `--chart "天文钟"` 匹配。

### 1.2 社区谱面《人是猫》（Phira #63591）

- 本机预搜：`C:\Users\ITEx\AppData\Local\Temp`、`Downloads`、`Desktop`、`Documents`、`D:\RasterBeat` 递归（深度 6，`*.pez` / `*renshimao*` / `*人是猫*`）→ **无既有 PEZ/谱面**（`D:\RasterBeat` 下仅本轮产物与 `build_agent\build\test_work\import_src\{import-test-song,corrupt,traversal}.pez` 等导入测试夹具）。
- Phira 搜索：`GET https://api.phira.cn/chart?page=1&search=%E4%BA%BA%E6%98%AF%E7%8C%AB` → `count=418`；命中 `id=63591`：
  - `name=人是猫`，`level="IN  Lv.12"`（双空格原样来自谱面，夹具 info.txt 归一为 `IN Lv.12`），`difficulty=12.800003`，`charter=芣苢子 feat.fuyi`，`composer=张卡斯 feat.洛天依`，`illustrator=""`，`description=新人初谱`，`ranked=false`，`reviewed=true`，`uploader=2697302`，`tags=[术力口, 洛天依, 中文VOCALOID, regular]`，`rating=0.9521043`，`ratingCount=16671`，`created/updated/chartUpdated=2026-07-02T07:26:14.082123Z`
  - 下载：`https://phira.5wyxi.com/files/fd47a8ce-d12e-4792-b30b-449a26701e55` → 2,280,147 B，`PK` 头（PEZ/zip）；曲绘 `https://phira.5wyxi.com/files/df794dd8-9de3-433c-9000-1e0f5ffcecd1`（未单独下载，PEZ 内已含）。
- PEZ 解包（`build\chart_validation\renshimao-unpack\`）：`1215939033294024.json`（1,929,934 B）、`1215939033294024.mp3`（2,125,316 B）、`1215939033294024.jpg`（133,242 B）、`info.yml`（642 B）、`info.txt`（305 B，PEZ 自带，Phira 导出用）。
- 夹具 `tests\media\community\renshimao\`（统一为与 Chronologika 同构的 info.txt 布局）：

| 文件 | 大小 (B) | 说明 / SHA-256 |
|---|---|---|
| `chart.json` | 1,929,934 | RPE 1.7，`a24107efe5a510b47ce959e7f213a528d4cb791a918d4275ac5e7cfea6d757fb` |
| `audio.mp3` | 2,125,316 | `ed6a6c7b85553be9196ddfd83ef1f25e54bb576901b27e2c5ec9d59eb7ded9ff` |
| `cover.jpg` | 133,242 | 曲绘 |
| `info.txt` | 172 | `Name: 人是猫` / `Composer: 张卡斯 feat.洛天依` / `Illustrator: 张卡斯` / `Charter: 芣苢子 feat.fuyi` / `Level: IN Lv.12` / `Audio: audio.mp3` / `Image: cover.jpg` / `Chart: chart.json`（`9a84a993…`） |
| `info-phera.yml` | 642 | 原 `info.yml` 留档（`9cb0a1fe…`） |
| `renshimao.pez` | 2,280,147 | 原 PEZ 留档（`cdaf978d…`），供后续 `--import` 测试 |

- 谱面元信息（RPE META）：`id=1215939033294024`，`RPEVersion=170`，`offset=-152`（秒 = −0.152），`duration=133.2`，`song=1215939033294024.mp3`，`background=1215939033294024.jpg`，`name=人是猫`，`composer=张卡斯 feat.洛天依`，`charter=芣苢子 feat.fuyi`，`level="IN  Lv.12"`，`illustration=""`（空；info.txt 的 `Illustrator: 张卡斯` 来自 `info-phera.yml` 的 `illustrator` 字段，Phira 显示与曲绘作者一致；如产品希望以 META 为准可再确认，本轮曲库详情面板未选中该条目，仅卡片显示标题/难度/物数）。
- 解析注意：MAP 中 `eventLayers` 的 L1–L3 每条 track 均只有 1 个默认事件（无额外层数据），因此 `doc/reference/chart-format.md:112`「仅取首层」限制对本谱无数据丢失；`easingType 102`、`visibleTime`、`yOffset` 等未在本轮逐事件核对（见 §7.1、§8）。

## 2. 运行命令（可复现）

所有命令在仓库根 `D:\RasterBeat\RasterBeat_workspace_20261216_224901` 下执行；`build\chart_validation\user` 为隔离用户目录（首次运行时自动创建）。

```powershell
# 曲库/资源包扫描（生成 scan.log 与曲库截图）
build_agent\rasterbeat.exe --screenshot build\chart_validation\scan-library.png --page library `
  --user-dir build\chart_validation\user --log build\chart_validation\scan.log

# autoplay 全曲（每个约 134–136 s 游戏时钟 + 音频时钟；实测墙钟 140–194 s）
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user `
  --chart chronologika-in --log build\chart_validation\chronologika-in.log --autoplay-run-limit 600
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user `
  --chart chronologika-hd --log build\chart_validation\chronologika-hd.log --autoplay-run-limit 600
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user `
  --chart renshimao --log build\chart_validation\renshimao.log --autoplay-run-limit 600
# 内置对照（标题含空格必须整体加引号，见 §7.2）
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user --chart "Neon Raster"   --log build\chart_validation\neon.log   --autoplay-run-limit 600
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user --chart "Glass Current" --log build\chart_validation\glass.log  --autoplay-run-limit 600
build_agent\rasterbeat.exe --autoplay-run --user-dir build\chart_validation\user --chart "Signal Horizon" --log build\chart_validation\signal.log --autoplay-run-limit 600

# 截图（游戏画面；--at 为谱面秒；--autoplay 显示自动演示；可加 --overlay pause|result）
build_agent\rasterbeat.exe --screenshot build\chart_validation\chronologika-in-56.5.png --page game `
  --chart chronologika-in --user-dir build\chart_validation\user --at 56.5 --autoplay `
  --log build\chart_validation\shot-chronologika-in-56.5.log
# 暂停弹层（--overlay pause 会强制 page=game）
build_agent\rasterbeat.exe --screenshot build\chart_validation\chronologika-in-pause.png --page game `
  --chart chronologika-in --user-dir build\chart_validation\user --at 60 --overlay pause `
  --log build\chart_validation\shot-chronologika-in-pause.log
# 结算弹层
build_agent\rasterbeat.exe --screenshot build\chart_validation\chronologika-in-result.png --page game `
  --chart chronologika-in --user-dir build\chart_validation\user --at 132 --overlay result `
  --log build\chart_validation\shot-chronologika-in-result.log
```

说明：
- 该 exe 是 GUI 子系统程序，PowerShell 直接 `&` 调用不会等待、`$LASTEXITCODE` 不可靠；本轮用 `Start-Process -PassThru -Wait`（或 `shots.ps1` 里的 `Start-Process` + `Wait-Process`）拿退出码，`--autoplay-run` 退出码 0 即成功。
- `--chart` 匹配是「标题或 id 的小写子串」（`src\app\App.cpp:1332-1341`）：`chronologika-in`、`chronologika-hd`、`renshimao` 命中的是 `user:chronologika-in` 等 id；`--chart "Chronologika"` 会同时命中 IN 与 HD（取库中首个），要区分请用 id 后缀或 `--chart "天文钟"`+`--chart` 不支持追加条件；直接写 `--chart "人是猫"` 可用。
- 独立统计脚本：`build\chart_validation\analyze.py`（自写 Phigros v1/v3 + RPE 解析器，独立于产品代码；输出 notes/类型/above-below/时长/密度/速度事件）→ `build\chart_validation\chart-stats.txt`；截图批处理 `build\chart_validation\shots.ps1`（`-Chart <id> -Prefix <p> -Times 56.5,57.4,...`）。
- 原始日志（`build\chart_validation\`）：`scan.log`、`chronologika-in.log`、`chronologika-hd.log`、`renshimao.log`、`neon.log`、`glass.log`、`signal.log`、`shot-*.log`、`help.txt`、`chart-stats.txt`。

## 3. 曲库扫描 / 资源包（`scan.log`）

```
[paths] pref: build\chart_validation\user
[paths] assets: D:\RasterBeat\RasterBeat_workspace_20261216_224901\build_agent\assets | icon: ...\assets\icon.png
[settings] build\chart_validation\user\settings.json existed=no theme=dark speed=1.000000 offset=0.000000 volume=0.800000 autoplay=0 reduceMotion=0
[audio] device opened
[respack] scanned: 5 from presets + 0 user -> 5 packs
[respack] active: <builtin> (Fluent drawing)
[library] 6 entries, 0 issues, selected=user:chronologika-hd
[library] user dir: build\chart_validation\user\charts
```

- 预设资源包 5/5 扫描成功、`textures=9 issues=0`：`frosted-glass`（毛玻璃，YN）、`pixelcrisis`（XiKeZaI）、`mika`（未花主题资源包［第2版］，崩坏破碎之境 × White-clove）、`sakura`（樱，XingLuELEC）、`relics-of-stars`（星遗物 - Relics of Stars，narase_KASI）。本轮所有运行使用 `<builtin>`（Fluent drawing），`--pack` 切换未实测（§8）。
- 曲库 6 条、0 issue；`build\chart_validation\scan-library.png` 与 `scan.log` 显示卡片/详情正确：
  - Chronologika / 天文钟 — HD Lv.9 · 456 音符（Phigros v3，选中）；IN Lv.13 · 776 音符
  - 人是猫 — IN Lv.12 · 578 音符（RPE v1.7）
  - Glass Current — IN Lv.12 · 175；Neon Raster — IN Lv.11 · 141；Signal Horizon — IN Lv.14 · 192
  - 详情面板（HD 选中）：谱师 `XMT小咩兔`、画师 `幽灵星`、等级 `HD Lv.9`、物量 `456 音符 · 469 判定点`、时长 `2:15`、格式 `Phigros v3`、来源 `用户曲库`。
  - 标题/曲师/难度/时长与来源数据一致；`2:15` = 音频 134.65 s（不是 contentEnd 126.67 s；HD 最后音符在 126.67 s，音频多 8 s 尾音）；IN 同理 `2:15`。`人 是猫` 卡片曲师显示 `张卡斯 feat.洛天依`（截图首图可见背景模糊曲绘与标题）。
  - 时间点统计（`chart-stats.txt`）：IN 776 notes（tap 595 / drag 93 / hold 82 / flick 6，above 653 / below 123），contentEnd=132.000；HD 456 notes（tap 321 / drag 119 / hold 13 / flick 3，above 381 / below 75），contentEnd=126.667；人是猫 578 notes（click 276 / flick 83 / drag 155 / hold 64，above 506 / below 72），contentEnd=132.213。`judgements = notes + 非零长 Hold 数`：858=776+82、469=456+13、642=578+64。
- 说明：曲库详情面板只捕获了 HD 选中态；IN 的 `858 判定点` 来自独立统计与 autoplay 日志（`judged=.../858`），未单独截图选中态；人是猫的详情面板（谱师/画师/时长）未单独捕获，仅卡片与日志。

## 4. autoplay 结果（日志原文，关键行）

公共前缀：`[play] start: user:<id> title=<title> autoplay=1 contentEnd=<c> audioDuration=<a> offset=0.000000 resultAtRaw=<r>`；`[autoplay-run]` 行如下。

### 4.1 Chronologika IN（`chronologika-in.log`，墙钟 ~140.6 s，exit 0）

```
[autoplay-run] playing "Chronologika / 天文钟" autoplay: notes=776 judgements=858 contentEnd=132.000000 audioDuration=134.651083 resultAtRaw=135.451083 fallback=0
[autoplay-run] finished in 135.456089s: score=1000000 acc=1.000000 P=858 G=0 B=0 M=0 maxCombo=858/858 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=776)
```

### 4.2 Chronologika HD（`chronologika-hd.log`，墙钟 ~150.3 s，exit 0）

```
[autoplay-run] playing "Chronologika / 天文钟" autoplay: notes=456 judgements=469 contentEnd=126.666667 audioDuration=134.651083 resultAtRaw=135.451083 fallback=0
[autoplay-run] finished in 135.452895s: score=1000000 acc=1.000000 P=469 G=0 B=0 M=0 maxCombo=469/469 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=456)
```

### 4.3 人是猫（`renshimao.log`，墙钟 ~194.4 s，exit 0）

```
[autoplay-run] playing "人是猫" autoplay: notes=578 judgements=642 contentEnd=132.212865 audioDuration=132.771708 resultAtRaw=133.571708 fallback=0
[autoplay-run] finished in 133.600692s: score=1000000 acc=1.000000 P=642 G=0 B=0 M=0 maxCombo=642/642 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=578)
```

### 4.4 内置对照（隔离用户目录 `build\chart_validation\user`、当前 exe）

| 谱面 | notes | judgements | contentEnd | audioDuration | resultAtRaw | maxCombo | fallback | 结果 / 墙钟 |
|---|---|---|---|---|---|---|---|---|
| Neon Raster | 141 | 150 | 33.750000 | 36.000000 | 36.800000 | 150/150 | 0 | PASS，49 s |
| Glass Current | 175 | 187 | 34.285714 | 36.000000 | 36.800000 | 187/187 | 0 | PASS，43.8 s |
| Signal Horizon | 192 | 201 | 33.000000 | 36.000000 | 36.800000 | 201/201 | 0 | PASS，112.3 s（截图并发期间） |

三首均 `score=1000000 acc=1.000000 AP=1 FC=1`、`finish` 用时 36.77–36.81 s（游戏时钟），与 `resultAtRaw=36.8` 一致 → 内置 3 首在当前 exe + 隔离用户目录下无回归；与旧基线（`build\autoplay-final.log`：Neon notes=141 judgements=150 contentEnd=33.75 audio=36.0 resultAtRaw=36.8）一致。

### 4.5 核对结论

- `notes` 与独立统计一致（776/456/578/141/175/192）；`judgements` 与 `notes + hold 数` 一致（858/469/642/150/187/201）。
- `contentEnd` 与独立统计的「最后音符/长条尾」一致：IN 132.000（末两个 5.33 s 长条 126.667..132）、HD 126.667、人是猫 132.213（末长条 128.767..129.983 之后还有音符；RPE 末 note 132.213 与 `offset -0.152` 后按秒计一致）。
- `resultAtRaw = max(contentEnd, audioDuration) + 0.8`：IN 134.651+0.8=135.451；HD 同；人是猫 132.772+0.8=133.572 ✓（截图进程里 MP3 估时 132.8065 → 133.6065，见 §7.5）。
- 6 次运行 `fallback=0`：OGG/MP3 均走真实音频时钟，未触发无音频兜底；`finished in` 与 `resultAtRaw` 差值 < 0.05 s，autoplay 由音频/时钟驱动到结算。
- 无 `[chart]` 解析警告/错误行；`scan.log` 无 issue；日志中无 panic/assert。

## 5. 截图清单与逐张检查

全部 `--page game --autoplay`（除曲库/暂停/结算），1280×800，`--at` 为谱面秒；每张日志 `shot-<name>.log` 含 `[play] start`、`[screenshot] game at=... overlay=none notes=<n> judged=<j>/<total>`、`[screenshot] OK frames=55 size=1280x800`。

| 文件（`build\chart_validation\`） | 时间点 | HUD（COMBO / SCORE） | 画面检查 |
|---|---|---|---|
| `chronologika-in-14.2.png` | 14.2 s | 76 / 0088578 | 细判线 + 黄长条 + 蓝音符；干净 |
| `chronologika-in-28.5.png` | 28.5 s | 153 / 0178321 | 倾斜线 0、两根绿长条、齿轮判定环；干净 |
| `chronologika-in-56.5.png` | 56.5 s | 356 / 0414918 | 密集黄长条 + 蓝音符，多线交叉；干净 |
| `chronologika-in-57.4.png` | 57.4 s | 379 / 0441724 | 线 0 抬到屏幕中部（速度 5 脉冲 57.333–57.5）+ 两根高长条；干净 |
| `chronologika-in-72.5.png` | 72.5 s | 466 / 0543123 | X 形交叉线 + 蓝音符；干净 |
| `chronologika-in-82.5.png` | 82.5 s | 569 / 0663170 | 两列蓝音符密排；干净 |
| `chronologika-in-126.9.png` | 126.9 s | 856 / 0997668 | 空台（见 §6.3，数据驱动）；HUD 正常 |
| `chronologika-in-130.png` | 130 s | 856 / 0997668 | 空台；进度条略进；HUD 正常 |
| `chronologika-in-pause.png` | 60 s + `--overlay pause` | 弹层后 381 / 0444055 | 居中「已暂停」弹层：继续游玩 / 重新开始 / 返回谱面库、曲名与 `Hundotte · IN Lv.13 · 自动演示`、Esc 提示；HUD 变暗；无残影/错位 |
| `chronologika-in-result.png` | 132 s + `--overlay result` | 858 / 1000000 | 「ALL PERFECT / SCORE 1000000」、准确率 100.00%、最大连击 858、P 858 / G 0 / B 0 / M 0、HUD 858/1000000；按钮「再来一次 / 返回谱面库」 |
| `chronologika-hd-13.2.png` | 13.2 s | 51 / 0108742 | 4 条竖线 + 横线 0，蓝音符；干净 |
| `chronologika-hd-54.5.png` | 54.5 s | 191 / 0407249 | 7 根黄长条阶梯 + 蓝音符；干净 |
| `chronologika-hd-56.2.png` | 56.2 s | 211 / 0449893 | 密集黄长条 + 蓝音符；顶部一根蓝条贴边（正常进场裁切） |
| `chronologika-hd-86.5.png` | 86.5 s | 320 / 0682302 | 4 根超长绿长条 + 密集斜向交叉线 + 蓝音符；干净（渲染耗时 6.7 min，环境慢，见 §7.3） |
| `chronologika-hd-104.png` | 104 s | 408 / 0869936 | 10 根阶梯状黄长条 + 2 枚蓝音符 + 斜向交叉线 + 右下角一根绿长条；干净（668,502 B；日志 `shot-chronologika-hd-104.log`：`judged=408/469`） |
| `renshimao-30.5.png` | 30.5 s | 133 / 0207165 | 斜线 + 2 根黄长条；曲绘模糊背景（人是猫）正常；干净 |
| `renshimao-52.9.png` | 52.9 s | 250 / 0389408 | 空台、仅一个判定环（线 0 速度脉冲 52.855–53.362：5000→1111.11→clamp 1000，随后 0 冻结；见 §7.1）；HUD 正常 |
| `renshimao-72.5.png` | 72.5 s | 387 / 0602803 | 8 枚蓝音符 + 底部线 0；干净（渲染 5.4 min，环境慢） |
| `renshimao-88.5.png` | 88.5 s | 500 / 0778816 | 绿长条 88.632..90.253 在 88.5 时呈「悬空缩短」：头帽 y≈495、尾帽 y≈200（线 0 速度 2.222→15.556→−2.222→0→…，长条按头/尾 floor 绘制，故尾端被压到头部上方约 0.9 单位处）；蓝音符在线 0；干净（见 §7.1） |
| `renshimao-122.9.png` | 122.9 s | 618 / 0962616 | 两根超长绿长条（122.28..124.51 线 0、122.686..124.51 线 1）自底部判定线向上穿出画面顶（尾端在屏外，符合 1.6 s×2.22 的行程）；底部判定环正常；干净（497,836 B；日志 `judged=618/642`，Hold 尾关键点） |
| `renshimao-129.png` | 129 s | 630 / 0981308 | 四根长条：左侧 128.767..129.983 长条头帽 y≈205、柱体接到底部判定线；右侧长条穿出画面顶；顶部中央短长条尾帽 y≈115；判定环正常；干净（520,681 B；日志 `shot-renshimao-129.log`：`judged=630/642`） |
| `scan-library.png` | —（`--page library`） | — | 6 张曲库卡片 + HD 详情面板；干净 |

> 全部 22 张均已落盘并逐张查看（IN 8 张时间点 + 暂停 + 结算 = 10；HD 5 张 = 13.2/54.5/56.2/86.5/104；人是猫 6 张 = 30.5/52.9/72.5/88.5/122.9/129；曲库 1 张）。截图日志命名：时间点为整数秒时文件为 `-129`、`-104`（如 `shot-renshimao-129.log`、`shot-chronologika-hd-104.log`），其余带小数（`shot-renshimao-122.9.log`）。
> 截图批耗时（`shots.ps1`）：HD 5 张 = 58.9 / 30.8 / 188.7 / 541.5 / 106.5 s；人是猫 6 张 = 62.4 / 29.9 / 335.8 / 408.5 / 104.4 / 128.5 s（并发/环境慢，见 §7.3）。

统一核对：
- HUD 分数 = `floor(1,000,000 × 已判定数 / 总判定点)`（全 PERFECT 时，向下取整）：IN 76/858→88578、356/858→414918、466/858→543123、569/858→663170、381/858→444055；HD 51/469→108742、191/469→407249、211/469→449893、320/469→682302、408/469→869936；人是猫 133/642→207165、250/642→389408、387/642→602803、500/642→778816、618/642→962616、630/642→981308 —— 与截图逐张吻合，且 `at=56.5` 的 `judged=356/858` 与 HUD 356 一致（截图日志可见）。
- 所有画面：音符形状（tap 胶囊、flick 带高光、drag、hold 头帽/尾帽/柱体）与判定线、判定环、HUD（顶部进度条、COMBO、SCORE、左侧暂停、自动演示徽标、底部曲名/曲师）均正常绘制；无缺失贴图、无黑块、无错位、无上一帧残留；暂停/结算弹层遮罩与按钮布局正常。
- 初始 empty 状态与曲绘背景：人是猫用曲绘模糊铺满；Chronologika 用官方曲绘模糊；内置曲正常。
- 渲染性能：空台、稀疏、密集帧在 1280×800 下均能出帧（55 帧截图）；无崩溃、无断言、无 GL 错误日志。

## 6. 修复批次对照结论

本批次修复点与验证证据（**本二进制 68b4e423… 为 lead 提供的最新修复版，未重建**）：

1. **Hold 尾**：`judgements = notes + hold 数` 且 autoplay 全 P 到 `maxCombo==judgements`、`AP=1`；IN 末两枚 5.33 s 长条（126.667..132）在 126.667 只判头（126.9/130 截图 856 = 858−2），132 判尾后在结算页得到 `P=858 maxCombo=858`；HD 的 13 根、人是猫的 64 根长条同样全计。→ 按预期工作。
2. **暂停**：`--overlay pause --at 60` 截图显示暂停弹层（继续/重开/返回），HUD 变暗，弹层下方残留的判定时间点与 `judged=381/858` 一致；无冻结帧/错位。交互式暂停/恢复（真实按键）未测（§8）。
3. **贴图**：22 张截图覆盖 6 张谱面（含官方 IN/HD、RPE 社区谱、内置 3 首）与曲库/暂停/结算；无缺失、无花屏、无错位；长条/音符/判定线/圆环/曲绘/HUD 均正常。→ 按预期工作。
4. **资源包**：`scan.log` 显示 5 个预设包全部扫描成功（`textures=9 issues=0`），`active: <builtin> (Fluent drawing)`；未出现资源包加载失败；`--pack` 切换/用户 respack 目录未实测（§8）。
5. **音频**：6 次 autoplay `fallback=0`，OGG（134.651 s）与 MP3（132.77–132.81 s）均以真实音频时钟推进到 `resultAtRaw`；HD/IN 的 contentEnd 早于音频结尾（126.67/132.0 < 134.65）时结算等音频走完（135.45），符合 `resultAtRaw = max(contentEnd, audioDuration) + 0.8`；无爆音/卡顿无法从日志判定，但无 fallback、无超时、无 `[audio]` 告警。→ 按预期工作（听感未验）。
6. **解析/曲库**：官方 Phigros v3（IN/HD）与社区 RPE 1.7（人是猫，含 311 个速度事件、负速度、5000 脉冲、offset −152 ms、MP3 音频）均解析成功；曲库标题/曲师/难度/时长/物数正确；无 issue、无警告。→ 按预期工作（RPE 高级字段未全覆盖，见 §7.1）。

## 7. 问题与观察（无阻塞级；按严重度）

### 7.1 [观察/产品确认] RPE 速度 5000→clamp 1000、0/负/30 倍速的视觉表现（人是猫）

- 现象：`人是猫` 的 RPE 速度事件原值出现 `5000`（108 次）、`70`、`−30`、`−10`、`0` 等。按 `doc/reference/chart-format.md:118` 的 `/4.5` 归一：`5000→1111.11`，被 `src\chart\Chart.cpp:867-868` clamp 到 `kMaxNoteSpeed=1000.0`（`Chart.cpp:43`）；`70→15.56`、`−30→−6.67`、`−10→−2.22`、`0→0`（冻结）、`10→2.22`。
- 视觉后果（截图可复现）：`renshimao-52.9.png` 空台（线 0 在 52.855–52.956 为 1000 倍、52.956–53.362 为 0 冻结，音符被瞬间甩走/冻结）；`renshimao-88.5.png` 长条 88.632..90.253 在 88.5 呈缩短悬空（15.556→−2.222→0 区段使尾 floor 与头 floor 接近）。autoplay 判定不受影响（PASS、AP），空台/压缩长条是数据+映射的预期结果，不是渲染崩溃或 Hold 尾缺陷。
- 需要产品/对照确认：`/4.5` + ±1000 clamp + 负速度/0 冻结是否与 Phira/RPE 官方播放器一致；本章未做 Phira 实机画面并排对比。若要对齐，需另立任务取 Phira 录屏或参考实现。复现：`--screenshot ... --page game --chart renshimao --at 52.9 --autoplay`。
- 另：RPE `eventLayers` 仅取首层（`chart-format.md:112`）在本谱无数据丢失（L1–L3 各仅 1 个默认事件）；`easingType 102`、`visibleTime`、`yOffset` 未逐事件核对，本谱未见异常。

### 7.2 [工具/自动化注意] `--chart` 含空格标题必须整体加引号

- 复现：`Start-Process build_agent\rasterbeat.exe -ArgumentList '--autoplay-run','--user-dir','build\chart_validation\user','--chart','Neon Raster',...` → 进程 `exit=2`，无日志（`--chart` 只吃到 `Neon`，`Raster` 成未知位置参数，CLI 解析失败）。改为 `--chart '"Neon Raster"'`（或直接传 `--chart Neon` / id）后 PASS。
- 这不是产品缺陷，但 CI/脚本拼参需注意；建议文档或 `--chart` 帮助里注明（当前 `--help` 示例未含带空格标题）。日志无输出故无法从日志定位，仅退出码 2。

### 7.3 [环境/CI 注意] 截图并发时极慢（非 CPU 瓶颈）

- 单进程一张截图正常 ~30–60 s（暂停 42.7 s、结算 38.3 s、HD 13.2 58.9 s、54.5 30.8 s、人是猫 52.9 29.9 s、`[screenshot] OK frames=55`）。同时跑 2–3 个截图进程（叠加 autoplay）时，单张耗时 2–9 min（IN 72.5 381.1 s、56.5 315 s、HD 86.5 541.5 s、人是猫 88.5 408.5 s、72.5 335.8 s、30.5 62.4 s、HD 104 106.5 s；另 HD 56.2 188.7 s、ren 129 128.5 s），期间各进程 CPU 累计仅 ~20 s（多次 `Get-Process` 采样几乎不涨），说明阻塞在隐藏窗口/GL/音频/OS 调度而非算力；同机 6 核、当时 CPU 占用 <10%。
- 影响：仅影响验证/截图流水线耗时；游戏内 autoplay 墙钟 140–194 s（游戏时钟 135.45/133.6 s，额外 ~1–60 s 为启动+扫描+收尾及并发争用）。
- 注意：截图 PNG 在 `frame()` 中每帧重写（`src\app\App.cpp:1308-1318`），文件 mtime 持续刷新到进程退出；批处理必须等 `[screenshot] OK` + 进程退出再读图，否则可能拿到半成品/旧帧。建议 CI 串行或 ≤2 并发，单张超时 ≥8 min。

### 7.4 [覆盖缺口] `--pack` 切换与 `--import` PEZ 导入未实测

- `--help` 有 `--pack <id>`（本次运行使用指定资源包，不写入设置；示例 `--pack relics-of-stars`）与 `--import <path>`（启动时导入 .pez/.zip 或谱面文件夹）。本轮为赶 25 分钟窗口，所有截图用 `active: <builtin>`；PEZ 导入流程未跑（夹具是手工归一化到 `user\charts\renshimao\`；`renshimao.pez` 留档在 `tests\media\community\renshimao\`）。
- 建议后续（不阻塞本批）：`--screenshot ... --page game --chart renshimao --at 56.2 --autoplay --pack relics-of-stars` 对比贴图；`--import tests\media\community\renshimao\renshimao.pez --user-dir <tmp>` 验证导入→曲库→autoplay 闭环。资源包扫描本身 5/5 通过。

### 7.5 [轻微] 音频时长估计跨次浮动；人是猫 info 元信息来自 info.yml 而非 META

- 人是猫 MP3：autoplay 日志 `audioDuration=132.771708`，截图日志 `audioDuration=132.806531`（差 ~35 ms，`resultAtRaw` 133.572 vs 133.607）；无功能影响，仅记录（MP3 帧/尾部估计或 ASR 差异）。Chronologika OGG 两次为 134.651083/134.651066，稳定。
- 人是猫 RPE META `illustration=""`；夹具 `Illustrator: 张卡斯` 取自 `info-phera.yml`（Phira 导出）。曲库详情面板未选中该条目，无法确认页面显示的是「张卡斯」还是空/`—`；如以 META 为准可改为空并留档说明。`level` 原值 `"IN  Lv.12"`（双空格）已归一为 `IN Lv.12`。
- 另：`renshimao` 的 `info.txt` 我按 Neon Raster 模板加了 `Charter`（RPE META 有 `charter` 字段，直接可用）；`Composer` 用 `张卡斯 feat.洛天依` 与 META 一致。

## 8. 未覆盖 / 建议后续

- 交互式暂停/恢复（真实按键或输入注入）与暂停后重开：只验证了 `--overlay pause` 渲染；`--overlay result` 只验证渲染与数值，未验证点击「再来一次/返回曲库」。
- `--pack` 切换、用户 respack 目录、`--import` PEZ 导入→扫描→autoplay 全链路（见 §7.4）。
- Phira/RPE 播放器视觉并排对照（速度 5000/负速度/0 冻结、长条压缩；见 §7.1）。
- 人是猫详情面板截图（曲师/画师/时长/格式/来源字段核对）；IN 详情面板选中态（`858 判定点` 已在日志/统计核对）。
- EZ 难度（未下载）；更多社区 RPE/PEZ 样本（本轮 1 张；`人是猫` 覆盖 TAP/DRAG/FLICK/HOLD 四类与 311 速度事件、MP3、曲绘）。
- 听感/音频爆音、长时间稳定性（仅 ~2–3 分钟每曲）、暂停后音频时钟恢复、窗口缩放/全屏（仅 1280×800 隐藏窗口截图）。
- 若需对 `--autoplay-run` 做 CI 断言：建议增加机器可读输出（如 `--autoplay-run --json`）；当前靠日志正则 + 退出码。

## 9. 附录：产物清单

- 夹具：`tests\media\community\chronologika-in\`、`tests\media\community\chronologika-hd\`、`tests\media\community\renshimao\`（含 `renshimao.pez`、`info-phera.yml` 留档）。
- 验证运行目录（临时，不入库）：`build\chart_validation\` — `user\`（settings/库缓存/`charts\` 副本）、`renshimao-unpack\`、`scan-library.png`、`chronologika-*.log`、`renshimao.log`、`neon.log`、`glass.log`、`signal.log`、`shot-*.log`、`help.txt`、`chart-stats.txt`、`analyze.py`、`shots.ps1`、各时间点 PNG。
- 合并后交付（`C:\rb_merge`，§10）：`assets\charts\community-01..08-*`（8 个社区条目，已 gitignore）+ `build\assets\charts\community-01..08-*`（新 exe 运行期实际读取的副本；`build/` 已 gitignore）；`tests\media\community\`；`build\chart_validation\`（29 张 PNG + 43 个 `.log`：`autoplay-*`、`select-*`、`library-11`、`new-*` 等）；`doc\dev\chart-validation-report.md`。
- 本报告：`doc\dev\chart-validation-report.md`。

## 10. 社区演示曲批次（`C:\rb_merge` 合并后：6 首 Phira + Chronologika IN/HD 双条目 + 新 exe 复验）

- 时间：2026-12-18 13:40–14:05（UTC+8）；验证人：charts；范围：合并后工作树 `C:\rb_merge`（`task-1` 的补充交付，lead 13:42 指示）。
- 二进制：`C:\rb_merge\build\rasterbeat.exe`，3,222,401 B，2026-12-18 13:40:03，`rasterbeat 0.1.0dev3`（含新选歌页 `--page select`、谱面库、`--import` PEZ 导入等；本轮未重新构建、未改动源码/构建脚本/内置 3 首）。
- 隔离用户目录：`build\chart_validation\run_user`（新 exe 首次运行 `settings.json existed=no`，无 `user\charts`；曲库 11 首全部来自 `build\assets\charts`）。
- 与 §1–§9 的关系：§1–§9 为 D: 旧工作区 dev.2 批次（旧 exe `build_agent\rasterbeat.exe`，SHA-256 `68b4e423…`）的验证；§10 是合并后新 exe 对 8 个社区条目的复验。**Chronologika IN/HD 与《人是猫》在新旧 exe 上的 `notes / judgements / contentEnd / audioDuration / resultAtRaw / score / P / maxCombo / AP / FC / fallback` 逐项完全相同**（对照 §4.1–4.3 与 §10.4），即新 exe 未引入解析/判定回归。
- 交付布局：`C:\rb_merge\assets\charts\community-01..08-*`（规范仓库位置，已被 `.gitignore` 的 `/assets/charts/community-*/` 忽略）＋ `C:\rb_merge\build\assets\charts\community-01..08-*`（运行期副本）。新 exe 的 `findAssetsDir` 优先取 `exeDir/assets`：从 `C:\rb_merge` 启动时日志为 `[paths] assets: C:\rb_merge\build\assets`、`[library] bundled dir: C:\rb_merge\build\assets\charts (exists=yes)`。**只放仓库根 `assets\charts` 时新 exe 只扫到 3 首内置**（实测 13:51：`[library] 3 entries`，`--song "人是猫"` 未匹配，见 §10.6 证据）；本机已同步到 `build\assets\charts`，随后 `[library] 11 entries, 0 issues`。`build/` 已 gitignore，`tests/media/` 亦已 gitignore，均不入库。
- 产物：`build\chart_validation\` 现有 **29 张 PNG**（旧批次 22 + 选歌/谱面库 4 + 新 exe 游玩/结算抽查 3）与 **43 个 `.log`**（旧批次 28 + 新批次 15）；本报告即其摘要。

### 10.1 8 个社区条目、`info.txt` 约定与来源

| 目录 | 曲名（`Name`） | 曲师 | 画师 | 谱师 | Level | 定数 EZ/HD/IN/AT | SliceAudioStart |
|---|---|---|---|---|---|---|---|
| `community-01-renshimao` | 人是猫 | 张卡斯 feat.洛天依 | 张卡斯 | 芣苢子 feat.fuyi | IN Lv.12 | 8 / 10 / 12 / 13 | 0.0 |
| `community-02-little-explorer` | little explorer | 天門/原田ひとみ | ちこたむ/KIMちー | CatGames Says Good Night To Sion | IN Lv.14 | 10 / 12 / 14 / 15 | 80.0 |
| `community-03-city-of-ashes` | City of Ashes | RAI | UK | 星幕_黧 | IN Lv.15 | 11 / 13 / 15 / 16 | 0.0 |
| `community-04-babaroque` | Babaroque (Original Mix) | cYsmix | Eric Dagley | 清水QR | IN Lv.14 | 10 / 12 / 14 / 15 | 5.0 |
| `community-05-goodworld` | GOODWORLD | EBIMAYO | EBIMAYO | 我 | IN Lv.15 | 11 / 13 / 15 / 16 | 0.0 |
| `community-06-chronostasis-2021` | Chronostasis 2021 | 黒皇帝 | 黒皇帝 | [Clock - Pixel] | IN Lv.16 | 12 / 14 / 16 / 16 | 0.0 |
| `community-07-chronologika` | Chronologika / 天文钟 | Hundotte | 幽灵星 | Ctymax vs. Barbarianerman | IN Lv.13 | 3.5 / 9.8 / 13.9 / 14 | 0.0 |
| `community-08-chronologika-hd` | Chronologika / 天文钟 (HD) | Hundotte | 幽灵星 | XMT小咩兔 | HD Lv.9 | 3.5 / 9.8 / 13.9 / 14 | 0.0 |

**`info.txt` 约定**（与 `assets/charts/neon-raster/info.txt` 同字段，另加选歌页需要的 4 列定数与试听起点）：`Name / Composer / Illustrator / Charter / Level` + `EZRanking / HDRanking / INRanking / ATRanking` + `SliceAudioStart` + `Audio / Image / Chart`。要点：
- 定数：社区 6 首按 `doc/guides/song-select-guide.md` 的演示定数（EZ=N−4、HD=N−2、IN=N、AT=N+1，AT 封顶 16；01 12→8/10/12/13、02 14→10/12/14/15、03 15→11/13/15/16、04 14→10/12/14/15、05 15→11/13/15/16、06 16→12/14/16/16）；Chronologika 用官方定数（`info` 分支 `difficulty.tsv`：`Chronologika.Hundotte 3.5 9.8 13.9`），官方无 AT → `ATRanking: 14` 为展示回退值（`Catalog.cpp` 回退公式 `AT = base+1`，base=13）。显式 `*Ranking` 优先于回退；选歌行/详情条显示 `floor(ranking)`（`floor(3.5)=3`、`floor(9.8)=9`、`floor(13.9)=13`、`floor(14)=14`）。
- `SliceAudioStart`：社区曲按原包试听起点（01/03/05/06 的 `previewStart/previewTime` 为 0.0；02 为 80.0；04 为 5.0）；Chronologika 0.0。
- 原包 `info.yml` 原样保留在目录中（原包自带的 `info.txt`/`info.csv` 改名为 `info-phera.txt`/`info-phera.csv` 留档，避免与统一 `info.txt` 混淆、也避免被产品读取）；规范文件名 `chart.json` / `audio.*` / `cover.*` 与原包 `info.yml` 的 `chart/music/illustration` 文件名映射、以及 `info.txt` 各字段推导，逐条写在各目录 `SOURCE.md`。
- 合并顺序（`src/phigros/Catalog.cpp`）：曲名/曲师以谱面 META 优先、`info.txt` 兜底；Illustrator/Charter 以 `info.txt` 优先、META 兜底 →《人是猫》RPE META 的 `illustrator` 为空，`info.txt`/原包写 张卡斯，曲库详情正确显示"画师 张卡斯"；原包缺 `info.txt` 的 04 仅靠 `info.yml` 与 META。
- 每个目录附 `SOURCE.md`：Phira id / 上传者 / 文件 URL / 曲绘 URL / 标签 / 评分 / 时间，或 Phigros_Resource 分支 / blob / SHA-256；PEZ 与谱面 SHA-256、文件映射、许可与"仅本地、不再分发"边界。

**来源 A：Phira 社区谱面（6 首；`https://api.phira.cn/chart?page=1&search=<标题>` 检索、`GET https://api.phira.cn/chart/<id>` 复核，2026-12-18 13:02–13:52 抓取）**

| 目录 | Phira id | 曲名（API） | `level` / `difficulty` | 上传者 | 评分 / 评分数 | PEZ 字节 | 文件 URL（`file` 字段） |
|---|---|---|---|---|---|---|---|
| `community-01-renshimao` | 63591 | 人是猫 | `"IN  Lv.12"` / 12.800003 | 2697302 | 0.9521043 / 16671（13:02）→16863（13:44） | 2,280,147 | `https://phira.5wyxi.com/files/fd47a8ce-d12e-4792-b30b-449a26701e55` |
| `community-02-little-explorer` | 15639 | little explorer | `"IN Lv.14"` / 14.500002 | 5883 | 0.30227432 / 171 | 9,356,896 | `https://phira.5wyxi.com/files/d880e640-7e7e-4f74-b2a4-02887e5eb47d` |
| `community-03-city-of-ashes` | 6278 | City of Ashes | `"IN Lv.15"` / 15.400002 | 266210 | 0.3265208 / 438 | 8,639,266 | `https://phira.5wyxi.com/files/b393843e-3eaf-46fd-8ab0-071d29c935c4` |
| `community-04-babaroque` | 308 | Babaroque (Original Mix) | `"IN"` / 14.0 | 1313 | 0.8621001 / 201 | 6,379,847 | `https://phira.5wyxi.com/files/9b00ac39-7a4e-40ff-b36b-02def19fbf42` |
| `community-05-goodworld` | 64 | GOODWORLD | `"AT"` / 15.600002 | 84 | 0.87283003 / 862 | 5,736,427 | `https://phira.5wyxi.com/files/3c135a9c-1768-4202-989c-290ff8bf807e` |
| `community-06-chronostasis-2021` | 229 | Chronostasis 2021 | `"AT"` / 16.0 | 750 | 0.9044417 / 2298 | 6,582,102 | `https://phira.5wyxi.com/files/4347f936-1116-4905-bc64-0cd17d8dfb39` |

曲目页：`https://phira.5wyxi.com/chart/<id>`。PEZ 解包后按 `info.yml` 的 `chart/music/illustration` 文件名映射为 `chart.json` / `audio.*` / `cover.*`（原文件名与字节数见各 `SOURCE.md`；解包目录保留在临时目录 `C:\Users\ITEx\AppData\Local\Temp\rb_comm\`，不入库）。

**来源 B：Chronologika / 天文钟（官方 Phigros；`7aGiven/Phigros_Resource`，chart 分支 head `f4540e2070bf2424218d473a0352f6f717ceba70`、music 分支 `999b8bd67de61bf371432253a71a79dbf51db1e4`、illustration 分支 `73148e273eeaccca2bbd4550b5a375a69e46fb8b`，13:03 查询；详见 §1.1 与目录 `SOURCE.md`）**

| 目录 | 谱面 | 谱面格式 | chart / audio / cover（字节） | 音频 | 说明 |
|---|---|---|---|---|---|
| `community-07-chronologika` | 官方 IN（`Chronologika.Hundotte.0/IN.json`，blob `425cda585b1f591603cffd0148758c9f3474d7c9`） | Phigros v3 | 1,355,822 / 3,953,070 / 2,938,760 | ogg | IN 定数 13.9；776 音符 / 858 判定点 |
| `community-08-chronologika-hd` | 官方 HD（`Chronologika.Hundotte.0/HD.json`，blob `bed3ed8ee9663979755c3989c8d47c1802f7b02c`） | Phigros v3 | 1,607,313 / 3,953,070 / 2,938,760 | ogg | HD 定数 9.8；456 音符 / 469 判定点；曲名后缀 `(HD)` 以便与 07 区分 |

| 目录 | 谱面来源 | 谱面格式（解析日志/统计） | chart / audio / cover（字节） | 音频 | 备注 |
|---|---|---|---|---|---|
| `community-01-renshimao` | Phira #63591 | RPE v1.7（`META.RPEVersion` 170） | 1,929,934 / 2,125,316 / 133,242 | mp3 | 14 线；原包 `info.yml` + `info-phera.txt` |
| `community-02-little-explorer` | Phira #15639 | RPE v1.4（140） | 35,918,981 / 5,146,727 / 2,739,366 | mp3 | 81 线；35.9 MB 最大谱面；`info.yml` + `info-phera.txt` |
| `community-03-city-of-ashes` | Phira #6278 | RPE v1.0.5（105） | 1,199,540 / 7,337,298 / 1,321,043 | mp3 | 26 线；含 6 个 fake 音符（`isFake:1`，type 4 Drag）；`info.yml` + `info-phera.txt` |
| `community-04-babaroque` | Phira #308 | RPE v1.1.3（113） | 1,560,338 / 6,268,725 / 92,106 | mp3 | 21 线；原包仅 `info.yml`（无 info.txt） |
| `community-05-goodworld` | Phira #64 | RPE v1.1.3（113） | 2,433,147 / 5,626,407 / 57,124 | ogg | 60 线；`info.yml` + `info-phera.txt` |
| `community-06-chronostasis-2021` | Phira #229 | Phigros v3（`formatVersion:3`，`numOfNotes:1250`） | 4,991,838 / 5,653,103 / 337,075 | mp3 | 30 线；原包 `info.yml` + `info.csv`→`info-phera.csv`；1250 音符 / 1357 判定点 |
| `community-07-chronologika` | Phigros 官方 IN | Phigros v3 | 1,355,822 / 3,953,070 / 2,938,760 | ogg | 21 线；见上方来源 B |
| `community-08-chronologika-hd` | Phigros 官方 HD | Phigros v3 | 1,607,313 / 3,953,070 / 2,938,760 | ogg | 22 线；见上方来源 B |

### 10.2 `#38206` vs `#63591` 核对（交接问题）

- 此前开发记录/交接中的《人是猫》谱面 id `38206` **不存在**：`GET https://api.phira.cn/chart/38206` → **HTTP 404 Not Found**。
- 实际 id 为 **#63591**：`GET https://api.phira.cn/chart?page=1&search=%E4%BA%BA%E6%98%AF%E7%8C%AB` → `count=418`，首条即 `id=63591`；`GET https://api.phira.cn/chart/63591` → 200，字段与 `SOURCE.md` 一致（`name=人是猫`、`level="IN  Lv.12"`、`difficulty=12.800003`、`charter=芣苢子 feat.fuyi`、`composer=张卡斯 feat.洛天依`、`illustrator=""`、`uploader=2697302`、`rating=0.9521043`、`ratingCount=16671`（13:02）→`16863`（13:44，实时变动）、`created/updated/chartUpdated=2026-07-02T07:26:14.082123Z`）。
- 结论：`38206` 是错误/过期 id，**正确 id 为 63591**；`community-01-renshimao`、`tests/media/community/renshimao` 与本报告均以 63591 为准。若历史代码/文档/提交信息里出现 38206，请一并更正（本轮未在仓库源码中发现 38206 引用，仅交接说明出现）。

### 10.3 autoplay 总表（8/8 PASS，新 exe）

运行方式：8 个 `--autoplay-run` 于 13:54:42 并发启动（每个独立进程、独立日志；`--user-dir build\chart_validation\run_user --autoplay-run-limit 600`；`--chart community-0X-*` 按条目 id 匹配）。全部 `exit=0`，日志无 `WARNING/FAIL/TIMEOUT/error`（8 个日志各 18 行）。

| 目录 / 日志 | 格式 | notes | judgements | contentEnd | audioDuration | P / G / B / M | maxCombo | AP / FC | fallback | score | 进程退出 / 墙钟 | 结论 |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| 01 renshimao `autoplay-renshimao.log` | RPE v1.7 | 578 | 642 | 132.212865 | 132.771708 | 642 / 0 / 0 / 0 | 642/642 | 1 / 1 | 0 | 1000000 | 0 / 145.6 s | **PASS** |
| 02 little-explorer `autoplay-little-explorer.log` | RPE v1.4 | 569 | 655 | 120.221571 | 128.575771 | 655 / 0 / 0 / 0 | 655/655 | 1 / 1 | 0 | 1000000 | 0 / 145.6 s | **PASS** |
| 03 city-of-ashes `autoplay-city-of-ashes.log` | RPE v1.0.5 | 1202 | 1285 | 139.200000 | 146.130063 | 1285 / 0 / 0 / 0 | 1285/1285 | 1 / 1 | 0 | 1000000 | 0 / 155.5 s | **PASS** |
| 04 babaroque `autoplay-babaroque.log` | RPE v1.1.3 | 959 | 1030 | 142.058824 | 149.134146 | 1030 / 0 / 0 / 0 | 1030/1030 | 1 / 1 | 0 | 1000000 | 0 / 162.1 s | **PASS** |
| 05 goodworld `autoplay-goodworld.log` | RPE v1.1.3 | 1000 | 1041 | 129.778182 | 131.655708 | 1041 / 0 / 0 / 0 | 1041/1041 | 1 / 1 | 0 | 1000000 | 0 / 162.1 s | **PASS** |
| 06 chronostasis `autoplay-chronostasis.log` | Phigros v3 | 1250 | 1357 | 138.448469 | 141.271271 | 1357 / 0 / 0 / 0 | 1357/1357 | 1 / 1 | 0 | 1000000 | 0 / 162.1 s | **PASS** |
| 07 chronologika-in `autoplay-chronologika-in.log` | Phigros v3 | 776 | 858 | 132.000000 | 134.651083 | 858 / 0 / 0 / 0 | 858/858 | 1 / 1 | 0 | 1000000 | 0 / 162.1 s | **PASS** |
| 08 chronologika-hd `autoplay-chronologika-hd.log` | Phigros v3 | 456 | 469 | 126.666667 | 134.651083 | 469 / 0 / 0 / 0 | 469/469 | 1 / 1 | 0 | 1000000 | 0 / 162.1 s | **PASS** |

> 墙钟 = 从 8 进程统一启动到该进程退出（含扫描/加载/音频初始化，8 个并发进程共享 CPU/音频设备）；`finished in` 为音频时钟驱动的游戏时长（`finished in 133.50 / 129.38 / 146.90 / 149.92 / 132.35 / 142.08 / 135.42 / 135.47 s`）。07/08 与 §4.1/4.2、01 与 §4.3 的数值逐项一致（音频时长估计的 ±35 ms 浮动见 §7.5/§10.8）。

**关键日志行（原文；完整日志在 `build\chart_validation\autoplay-*.log`）**：

```
-- autoplay-renshimao.log
[autoplay-run] playing "人是猫" autoplay: notes=578 judgements=642 contentEnd=132.212865 audioDuration=132.771708 resultAtRaw=133.571708 fallback=0
[autoplay-run] finished in 133.501455s: score=1000000 acc=1.000000 P=642 G=0 B=0 M=0 maxCombo=642/642 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=578)
-- autoplay-little-explorer.log
[autoplay-run] playing "little explorer" autoplay: notes=569 judgements=655 contentEnd=120.221571 audioDuration=128.575771 resultAtRaw=129.375771 fallback=0
[autoplay-run] finished in 129.382819s: score=1000000 acc=1.000000 P=655 G=0 B=0 M=0 maxCombo=655/655 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=569)
-- autoplay-city-of-ashes.log
[autoplay-run] playing "City of Ashes" autoplay: notes=1202 judgements=1285 contentEnd=139.200000 audioDuration=146.130063 resultAtRaw=146.930063 fallback=0
[autoplay-run] finished in 146.901554s: score=1000000 acc=1.000000 P=1285 G=0 B=0 M=0 maxCombo=1285/1285 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=1202)
-- autoplay-babaroque.log
[autoplay-run] playing "Babaroque (Original Mix)" autoplay: notes=959 judgements=1030 contentEnd=142.058824 audioDuration=149.134146 resultAtRaw=149.934146 fallback=0
[autoplay-run] finished in 149.919610s: score=1000000 acc=1.000000 P=1030 G=0 B=0 M=0 maxCombo=1030/1030 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=959)
-- autoplay-goodworld.log
[autoplay-run] playing "GOODWORLD" autoplay: notes=1000 judgements=1041 contentEnd=129.778182 audioDuration=131.655708 resultAtRaw=132.455708 fallback=0
[autoplay-run] finished in 132.353336s: score=1000000 acc=1.000000 P=1041 G=0 B=0 M=0 maxCombo=1041/1041 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=1000)
-- autoplay-chronostasis.log
[autoplay-run] playing "Chronostasis 2021" autoplay: notes=1250 judgements=1357 contentEnd=138.448469 audioDuration=141.271271 resultAtRaw=142.071271 fallback=0
[autoplay-run] finished in 142.077439s: score=1000000 acc=1.000000 P=1357 G=0 B=0 M=0 maxCombo=1357/1357 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=1250)
-- autoplay-chronologika-in.log
[autoplay-run] playing "Chronologika / 天文钟" autoplay: notes=776 judgements=858 contentEnd=132.000000 audioDuration=134.651083 resultAtRaw=135.451083 fallback=0
[autoplay-run] finished in 135.416274s: score=1000000 acc=1.000000 P=858 G=0 B=0 M=0 maxCombo=858/858 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=776)
-- autoplay-chronologika-hd.log
[autoplay-run] playing "Chronologika / 天文钟 (HD)" autoplay: notes=456 judgements=469 contentEnd=126.666667 audioDuration=134.651083 resultAtRaw=135.451083 fallback=0
[autoplay-run] finished in 135.465378s: score=1000000 acc=1.000000 P=469 G=0 B=0 M=0 maxCombo=469/469 AP=1 FC=1 fallback=0
[autoplay-run] PASS (entry notes=456)
```

公共日志行（8 个 autoplay 日志相同）：`RasterBeat v0.1.0dev3`；`[autoplay-run] user dir: build\chart_validation\run_user\charts bundled: C:\rb_merge\build\assets\charts`；`[audio] device opened`；`[respack] scanned: 5 from presets + 0 user -> 5 packs`；`[library] 11 entries, 0 issues, selected=bundled:community-01-renshimao`；`[library] bundled dir: C:\rb_merge\build\assets\charts (exists=yes)`。无解析警告、无 fallback、无曲库 issue。

### 10.4 独立统计核对（`notesAbove`/`notesBelow`、Hold 尾、fake 音符）

口径：RPE 音符在 `judgeLineList[].notes`（`above`: 1=线上、2/0=线下；type：1 Tap / 2 Hold / 3 Flick / 4 Drag，与 `Chart.cpp:887-891` 一致）；官方 v3 在 `judgeLineList[].notesAbove/notesBelow`（type：1 Tap / 2 Drag / 3 Hold / 4 Flick，`Chart.cpp:470-473`；Hold 以 `holdTime>0` 计）。判定点 = 非 fake 音符数 + Hold 尾数（每个 Hold 计 2，`Chart.cpp:1362-1371` `totalJudgements()` 跳过 fake）。

| 目录 | 独立统计（原始条目 → 去 fake 后 notes） | Hold 尾 | 判定点 = notes + Hold | autoplay notes | autoplay judgements | 一致 |
|---|---|---|---|---|---|---|
| 01 renshimao | above 506 + below 72 = 578 → 578 | 64 | 642 | 578 | 642 | ✓ |
| 02 little-explorer | above 543 + below 26 = 569 → 569 | 86 | 655 | 569 | 655 | ✓ |
| 03 city-of-ashes | above 1180 + below 28 = **1208 条目**；其中 6 个 `isFake:1` 的 type 4（Drag）→ **1202** | 83 | 1285 | 1202 | 1285 | ✓ |
| 04 babaroque | above 956 + below 3 = 959 → 959 | 71 | 1030 | 959 | 1030 | ✓ |
| 05 goodworld | above 992 + below 8 = 1000 → 1000 | 41 | 1041 | 1000 | 1041 | ✓ |
| 06 chronostasis-2021 | above 1182 + below 68 = 1250 → 1250 | 107 | 1357 | 1250 | 1357 | ✓ |
| 07 chronologika | above 776 + below 0 = 776 → 776 | 82 | 858 | 776 | 858 | ✓ |
| 08 chronologika-hd | above 451 + below 5 = 456 → 456 | 13 | 469 | 456 | 469 | ✓ |

- 8/8 `notes` 与独立统计一致；`judgements` = `notes` + Hold 尾，8/8 一致；`AP=1 FC=1`、`maxCombo == judgements`、`score=1000000 acc=1.000000`。
- 03 是唯一含 fake 音符的条目：product `note.fake = isFake || 时间哨兵`（`Chart.cpp:899-926`；哨兵见 `Chart.cpp:35-36`），`totalJudgements()` 跳过 fake（`Chart.cpp:1362-1371`），因此 `notes=1202`（=1208−6）、`judgements=1285`（=1202+83）；autoplay 的 `notes/judgements/P` 与该口径一致，6 个 fake 音符未被计入/判定，符合 RPE/Phira 语义（fake 为不判定音符），无异常。
- 02 为最大谱面（35.9 MB / 81 线 / 569 音符），加载与 autoplay 正常（无超时、无警告）；其 `audioDuration` 128.58 s 短于 contentEnd+… 之外无异常（contentEnd 120.22 s）。

### 10.5 选歌页 / 谱面库（新 exe，4 张截图）

命令（cwd `C:\rb_merge`，`--user-dir build\chart_validation\run_user`，单跑约 18–22 s/张，全部 exit 0）：
```
build\rasterbeat.exe --screenshot build\chart_validation\select-local.png --page select --song "人是猫" --user-dir build\chart_validation\run_user --log build\chart_validation\select-local.log
build\rasterbeat.exe --screenshot build\chart_validation\select-chronologika.png --page select --song "Chronologika" --difficulty in --user-dir build\chart_validation\run_user --log build\chart_validation\select-chronologika.log
build\rasterbeat.exe --screenshot build\chart_validation\select-chronologika-hd.png --page select --song "chronologika-hd" --difficulty hd --user-dir build\chart_validation\run_user --log build\chart_validation\select-chronologika-hd.log
build\rasterbeat.exe --screenshot build\chart_validation\library-11.png --page library --user-dir build\chart_validation\run_user --log build\chart_validation\library-11.log
```
- 关键日志：4 个日志均 `[library] 11 entries, 0 issues, selected=bundled:community-01-renshimao`；`select-local.log`：`[select] cli: song="人是猫" -> bundled:community-01-renshimao difficulty=0`、`[select] screen init: ready=1 songs=11 selected=community-01-renshimao "人是猫" difficulty=0 ...`、`[select] enter song=bundled:community-01-renshimao ...`；`select-chronologika.log`：`[select] cli: song="Chronologika" -> bundled:community-07-chronologika difficulty=2`、`selected=community-07-chronologika "Chronologika / 天文钟" difficulty=2`；`select-chronologika-hd.log`：`[select] cli: song="chronologika-hd" -> bundled:community-08-chronologika-hd difficulty=1`、`selected=community-08-chronologika-hd "Chronologika / 天文钟 (HD)" difficulty=1`；4 个日志均 `[screenshot] OK frames=55 size=1280x800`。

逐张检查（已 `read_image`）：
- `select-local.png`（598,832 B，17.8 s）：选歌页共 11 首（列表一屏可见 8 行；其余 3 首内置在下方可滚动区）。可见：人是猫 8 EZ（选中，封面+"张卡斯 feat.洛天依"）、little explorer 10、City of Ashes 11、Babaroque (Original Mix) 10、GOODWORLD 11、Chronostasis 2021 12、Chronologika / 天文钟 3、Chronologika / 天文钟 (HD) 3；底部定数条 8 / 10 / 12 / 13，EZ 高亮；右下"开始"。曲绘/曲师/排序/定数均正确，无缺图/错位/截断异常。
- `select-chronologika.png`（1,370,880 B，22.4 s）：IN 难度（红色 IN 高亮），选中 `Chronologika / 天文钟`（行显示 13，副标题 Hundotte，详情 "IN"），定数条 **3 / 9 / 13 / 14**（官方 3.5/9.8/13.9 取整 + AT 回退 14）；列表 IN 列：Babaroque 14、GOODWORLD 15、Chronostasis 2021 16、Chronologika 13、Chronologika HD 13、Glass Current 12、Neon Raster 11、Signal Horizon 14；曲绘/画师 幽灵星/曲师 Hundotte 正确。
- `select-chronologika-hd.png`（1,368,592 B，22.1 s）：HD 难度（蓝色 HD 高亮），选中 `Chronologika / 天文钟 (HD)`（行显示 9，副标题 Hundotte，详情 "HD"），定数条 3 / 9 / 13 / 14（HD 高亮）；列表 HD 列：Babaroque 12、GOODWORLD 13、Chronostasis 2021 14、Chronologika（IN 条目）9、Glass Current 8、Neon Raster 7、Signal Horizon 10；正常。
- `library-11.png`（837,587 B，18.4 s）：谱面库 11 条目（网格可滚动；可见 6 张完整卡片 + 3 张部分 + 下方 2 张内置）：人是猫 IN Lv12 578 音符 RPE v1.7、little explorer IN Lv14 569 音符 RPE v1.4、City of Ashes IN Lv15 1202 音符 RPE v1.0.5、Babaroque (Original Mix) IN Lv14 959 音符 RPE v1.1.3、GOODWORLD IN Lv15 1000 音符 RPE v1.1.3、Chronostasis 2021 IN Lv16 1250 音符 Phigros v3、Chronologika IN Lv13、Chronologika (HD) HD Lv9、Glass Current IN Lv12；详情面板：人是猫 / 曲师 张卡斯 feat.洛天依 / 谱师 芣苢子 feat.fuyi / 画师 张卡斯 / 等级 IN Lv.12 / 物量 578 音符 · 642 判定点 / 时长 2:13 / 格式 RPE v1.7 / 来源 内置演示曲；全部曲绘正常加载（6 张社区封面 + Chronologika 封面），无缺图/错位。
- 补充证据（首次运行、镜像前的失败态，13:51，`select-local.log` 已被覆盖前值，记录于本报告）：`[paths] assets: C:\rb_merge\build\assets`、`[library] 3 entries, 0 issues`、`[library] bundled dir: C:\rb_merge\build\assets\charts`、`[select] --song not matched by title/id yet: "人是猫"`、`[select] --song not found by the screen: "人是猫" (keeping the first song)`、`selected=glass-current "Glass Current"` → 仅放仓库根 `assets\charts` 时新 exe 看不到社区曲；把 8 个目录同步到 `build\assets\charts` 后即 11 首、`--song "人是猫"` 正常命中。**交付/换机注意：构建或启动脚本需保证 `build\assets\charts` 含 `community-*`（或让 exe 解析到仓库根 `assets`）；本机已同步。**

### 10.6 新 exe 游玩/结算抽查（3 张截图）

| 截图 | 命令要点 | 日志摘要 | 画面检查 |
|---|---|---|---|
| `new-renshimao-72.5.png`（543,881 B，20.4 s） | `--page game --chart community-01-renshimao --at 72.5 --autoplay` | `[play] start: bundled:community-01-renshimao title=人是猫 autoplay=1 contentEnd=132.212865 audioDuration=132.806531 ...`；`[screenshot] game at=72.500000 overlay=none notes=578 judged=387/642`；`[screenshot] OK frames=55` | COMBO 387、SCORE 0602803；8 条蓝色音符 + 判定线/圆环，曲绘模糊背景正常；**与旧 exe `renshimao-72.5.png` 同一帧（COMBO/SCORE 相同）**，无回归 |
| `new-chronostasis-135.png`（392,565 B，19.0 s） | `--page game --chart community-06-chronostasis-2021 --at 135 --autoplay` | `[play] start: ... title=Chronostasis 2021 ... contentEnd=138.448469 audioDuration=141.296327 ...`；`[screenshot] game at=135.000000 overlay=none notes=1250 judged=1340/1357`；`[screenshot] OK` | COMBO 1340、SCORE 0987472（=⌊1,000,000×1340/1357⌋）；4 条蓝色音符 + 底部多条平行判定线/圆环，曲绘背景正常，无缺贴图/错位 |
| `new-babaroque-result.png`（119,184 B，17.0 s） | `--page game --chart community-04-babaroque --at 142 --overlay result --autoplay` | `[play] start: ... title=Babaroque (Original Mix) ... contentEnd=142.058824 audioDuration=149.185306 ...`；`[screenshot] overlay=result score=1000000 AP=1 maxCombo=1030`；`[screenshot] OK` | 结算弹层：ALL PERFECT、SCORE 1000000、准确率 100.00%、最大连击 1030、P 1030 / G 0 / B 0 / M 0；标题 Babaroque (Original Mix) / cYsmix · IN Lv.14 · 自动演示；HUD 1030 / 1000000；"再来一次 / 返回谱面库"按钮正常 |

- 3 张均 exit 0、`[screenshot] OK`、画面无崩溃/黑屏/缺贴图/旧帧残留；新 exe 的 game/result 渲染路径在社区曲上正常。
- 音频时长估计跨次浮动（同 §7.5）：01 `132.771708`（autoplay）vs `132.806531`（截图）；04 `149.134146` vs `149.185306`；06 `141.271271` vs `141.296327`；contentEnd 与 notes/judgements 不变，`resultAtRaw` 随之微移，无功能影响；OGG（05/07/08）稳定。

### 10.7 对照当前修复批次与新 exe 的结论

- **8/8 社区条目 autoplay PASS**：`AP=1 FC=1 fallback=0`、`score=1000000 acc=1.000000`、退出码 0；无解析警告、无扫描 issue、无崩溃。覆盖 RPE 1.7 / 1.4 / 1.0.5 / 1.1.3（×2）与官方 Phigros v3（×3）；14–81 条判定线、456–1250 音符、线上/线下双侧音符（08 有 5 个 below、04 有 3 个、06 有 68 个）均正常；03 的 6 个 fake 音符按语义排除（`notes 1202 = 1208−6`，`judgements 1285 = 1202+83`）。
- **新 exe 未引入回归**：Chronologika IN/HD、人是猫的 autoplay 结果与旧 exe 的 §4.1–4.3 逐项一致；`renshimao-72.5` 同帧 HUD 一致；新选歌页/谱面库工作正常（`11 entries, 0 issues`，`--song` 中文/英文/`--difficulty` 均正确命中，曲绘/曲师/画师/定数/物量/时长/格式/来源显示正确）。
- **对照修复批次**：Hold 尾计入判定与结算（AP/FC、`maxCombo=judgements`）、暂停/结算弹层（旧 exe §5 + 新 exe 结算抽查）、贴图/曲绘/资源包扫描（5/5 包 0 issue）、音频（OGG/MP3 全部 `fallback=0`，无静音回退）均按预期工作；社区 RPE 解析（多版本、fake 音符、多线、长 Hold、变速）无异常。
- **观察项（非阻塞，均不影响本批发布）**：
  1. [交付/运行] 新 exe 优先读 `exeDir/assets`（`build\assets`）；只放仓库根 `assets\charts` 会扫不到社区曲（实测 3 entries）。已同步到 `build\assets\charts`；换机/重建 `build` 后需重同步，或让构建/启动脚本复制 `assets → build\assets`，或将 `findAssetsDir` 的候选顺序调整为优先仓库根 `assets`（源码改动，未做，交由 lead 决策）。
  2. [自动化] `--autoplay-run-limit` 默认 90 s，小于全部 8 首社区曲的音频/结算时长（`resultAtRaw` 129.4–149.9 s）→ 不显式传 `--autoplay-run-limit` 时这 8 首都会 `TIMEOUT`（内置 3 首 36.8 s 不受影响）。本轮统一传 `600`；CI/脚本请传 `≥160`（建议 180/300）。
  3. [设计/操作] 每个条目只承载一张谱面，选歌页 4 列定数是同一谱面的展示定数（"开始"播放的始终是条目谱面）：Chronologika 因此拆 07（IN）/08（HD）；`--song "Chronologika"` 命中 07（IN），HD 用 `--song "chronologika-hd"`；`--difficulty` 只切换定数列/详情（`--song "Chronologika" --difficulty hd` 会选中 07 并显示 HD 9，但实际游玩 IN 谱面）——操作/文档注意，非缺陷。
  4. [元信息] 01 的 RPE META `illustrator` 为空（`info.txt`/原包补 张卡斯）；04 原包无 `info.txt`；06 原包为 `info.csv`；01 RPE `META.level="IN  Lv.12"` 双空格已归一为 `IN Lv.12`；均已在 `info.txt`/`SOURCE.md` 记录，显示正常。
  5. [时长口径] 曲库详情"时长"取音频时长（Chronologika 2:15 而 contentEnd 126.667 s=2:07；01 2:13=音频 132.77 s），非 contentEnd；展示口径说明，非缺陷。
  6. [覆盖缺口] 见 §10.8。
- **未覆盖 / 建议后续**：`--import <pez>` 导入流程未用新 exe 实测（本轮夹具为解包后规范化目录；`renshimao.pez` 仅留档于 `tests/media/community/renshimao/`）；`--select-flow-test` 未跑；选歌列表滚动/键盘/试听（`--demo-records`）未截图验证；`--pack` 切换未视觉验证（§7.4 同）；交互式暂停/恢复与真实按键游玩未测（仅 `--overlay pause`/`result` 截图 + autoplay 全曲）；未对照 Phira 实机渲染（RPE 速度映射/5000→clamp 1000 仍属 §7.1 观察项）；新 exe 未重拍 Chronologika IN/HD 的 13 张游戏截图（沿用旧 exe §5；新 exe 已用 3 张社区曲画面+结算抽查），Chronologika 在新 exe 的 autoplay/曲库/选歌均已复验。

---

### 变更记录

- 13:27 初稿落盘（IN/HD/人是猫/内置 autoplay、IN 8 张 + 暂停/结算、HD 4 张、人是猫 4 张、曲库）。
- 13:29 补入最后 3 张截图（`chronologika-hd-104`、`renshimao-122.9`、`renshimao-129`）并复核：三张均 exit 0 / `[screenshot] OK`，画面正常（见 §5 表），无新问题；最终 22 张 PNG 全部落盘并查看。
- 最终结论未变：6 次 autoplay PASS（AP/FC/fallback=0），无阻塞级缺陷；gimmick/速度映射（§7.1）仍为唯一「需产品/Phira 对照确认」的观察项，不影响本批修复结论。
- 13:42–13:52 收到 lead 合并后交付要求：6 首 Phira 社区曲 + Chronologika IN/HD 双条目整理为 `community-01..08-*`，落 `C:\rb_merge\assets\charts`；镜像到 `build\assets\charts` 后新 exe 扫到 11 首（`[library] 11 entries, 0 issues`）；`#38206` 经核不存在（HTTP 404），正确 id 为 `#63591`。
- 13:54 8 个 `--autoplay-run` 并发（`--autoplay-run-limit 600`）全部 PASS：renshimao 578/642、little-explorer 569/655、city-of-ashes 1202/1285、babaroque 959/1030、goodworld 1000/1041、chronostasis 1250/1357、chronologika-in 776/858、chronologika-hd 456/469；AP=1 FC=1 fallback=0，`notes`/`judgements` 与独立统计一致（03 的 6 个 fake 音符已排除）。
- 14:00 选歌/曲库 4 张 + 新 exe 游玩/结算抽查 3 张 PNG 查看正常（共 29 张）；补入 §10（社区演示曲批次：来源、info.txt/SOURCE.md、autoplay 总表与日志原文、独立统计、选歌/曲库截图、新 exe 对照结论、观察项与未覆盖）；报告定稿。
