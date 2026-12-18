# 谱面验证报告：Chronologika（天文钟）· 社区《人是猫》· 内置对照

- 日期：2026-12-18（13:00–13:30，UTC+8）
- 验证人：charts（subagent），由 lead 派发 task-1
- 二进制：`build_agent\rasterbeat.exe`，2,869,736 B，SHA-256 `68b4e4230ca65fcf2e69a566e76909180f7cac95029b9b3dac154a68714e310e`（当前修复批次，验证期间未重建/未替换；`--version` = `rasterbeat 0.1.0dev3`）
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
- 本报告：`doc\dev\chart-validation-report.md`。

---

### 变更记录

- 13:27 初稿落盘（IN/HD/人是猫/内置 autoplay、IN 8 张 + 暂停/结算、HD 4 张、人是猫 4 张、曲库）。
- 13:29 补入最后 3 张截图（`chronologika-hd-104`、`renshimao-122.9`、`renshimao-129`）并复核：三张均 exit 0 / `[screenshot] OK`，画面正常（见 §5 表），无新问题；最终 22 张 PNG 全部落盘并查看。
- 最终结论未变：6 次 autoplay PASS（AP/FC/fallback=0），无阻塞级缺陷；gimmick/速度映射（§7.1）仍为唯一「需产品/Phira 对照确认」的观察项，不影响本批修复结论。
