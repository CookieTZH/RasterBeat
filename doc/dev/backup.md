# RasterBeat 备份与恢复

> [!NOTE]
>
> 适用版本 v0.1.0dev3 ｜ 更新 2026-12-18 ｜ 状态 稳定
>
> 对应代码 `scripts/backup-usb.ps1`

本文说明如何把当前工作目录完整备份到 U 盘 `D:\RasterBeat\` 下的新文件夹，并校验备份可用；不讲 Git 提交与发布流程。项目曾因电脑死机丢失过半成品，备份是每次交付前的必做步骤。

## 备份什么

源是当前工作目录（仓库根）。目标是 `D:\RasterBeat\RasterBeat_workspace_<YYYYMMDD_HHmmss>\`，每次运行创建新目录，不覆盖历史备份，也不改动 `D:\RasterBeat\` 里已有的 `icon/`、`assets/`、`respack/`、`README.md`、`ref/` 等文件。

| 内容 | 是否备份 | 说明 |
| :--- | :--- | :--- |
| `.git/`、`src/`、`tests/`、`doc/`、`scripts/`、`resources/` | 是 | 源码、测试、文档、截图与脚本 |
| `assets/` | 是 | 含 `assets/presets/` 社区资源包（自 v0.1.0dev3 起随仓库与发行包分发）与 `assets/charts/community-*` 社区演示曲（本地-only，不在 Git 仓库，但备份保留） |
| `build/` | 是 | 可执行文件、`SDL3.dll`、`assets/`（含社区曲与预设）、`resources/` 与 Mesa 软渲染 DLL，备份后可直接运行 |
| `third_party/` | 是 | SDL3、miniaudio、stb、nlohmann/json、miniz 与许可 |
| `README.md`、`CHANGELOG.md`、`CMakeLists.txt`、`CMakePresets.json`、`.gitignore`、`.gitattributes` | 是 | 构建与仓库配置 |
| `build_t1/`、`build_t2/`、`build_t3/`、`build_tools/`、`build_assets/`、`build_debug/`、`__pycache__/` | 否 | 代理临时构建、Mesa 下载缓存与测试产物，可重建 |
| 用户数据 `%APPDATA%\CookieTZH\RasterBeat\` | 否 | `settings.json`、`records.json`、用户导入的谱面与资源包；需要时单独复制 |

> [!WARNING]
>
> 备份目录必须位于 `D:\RasterBeat\` 下且使用新的时间戳文件夹。不要直接覆盖 `D:\RasterBeat\assets`、`icon`、`respack`、`ref` 或 `README.md`——它们是项目方与社区素材的原始位置。

## 执行备份

在仓库根目录运行备份脚本。脚本使用 `robocopy /E /COPY:DAT` 复制文件，排除上表中的临时目录，并在完成后核对文件数与总字节数、写出清单。

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\backup-usb.ps1
```

成功标志：脚本打印目标目录（形如 `D:\RasterBeat\RasterBeat_workspace_20261216_223500`）、文件数与总字节数；目标目录内出现 `backup-manifest.txt`，记录源、目标、时间、文件数、字节数与关键文件 SHA256。

可选参数：`-DestinationRoot D:\RasterBeat` 指定 U 盘根；`-VerifyOnly` 只校验已有备份；具体以脚本 `-Help` 为准。若 `D:\RasterBeat` 不存在或不可写，脚本应报错退出，不得静默成功。

## 校验备份可用

1. 比较文件数与总字节数：脚本输出中“源 / 目标”两行应一致（排除项允许差异，但脚本应分别报告源复制集与目标集）。
2. 脚本会在备份内运行一次 `--screenshot` 快速自检（使用隔离的 `--user-dir`、`--log` 与临时输出，结束后清理）；成功时输出 `backup rasterbeat.exe screenshot OK`。不要仅凭 `--version` 判断可运行：它是 GUI 子系统程序，只有在附着到父控制台时才把版本号写到 stdout，重定向/无控制台时没有输出。手工验证可用：
   ```powershell
   .\build\rasterbeat.exe --user-dir build\_verify\userdata --page library --screenshot build\_verify\verify.png --log build\_verify\verify.log
   ```
   退出码 0、PNG 生成且日志含 `[screenshot] OK` 即通过；Mesa DLL 已随 `build/` 复制，无需额外环境变量。
3. 核对 `backup-manifest.txt` 中关键文件（`build/rasterbeat.exe`、`build/SDL3.dll`、`src/main.cpp`、`assets/charts/neon-raster/chart.json`、`doc/guide.md`、`README.md`）的 SHA256 与源一致。
4. 备份目录中应存在 `assets/presets/`（5 套社区资源包，随仓库/发行包分发）、`assets/charts/community-*`（8 个目录：6 首 Phira 社区演示曲 + 官方《Chronologika》IN/HD 验证谱，含 `SOURCE.md`，仅本地/备份）与 `doc/img/app/`（含 `app-10..15` 选歌页截图）；若用于公开分发，先按[素材来源与许可](../../assets/NOTICE-来源与许可.md)处理社区演示曲——它们只允许随本地/U 盘备份保留，不进入公开 Git 仓库；资源包自 v0.1.0dev3 起已随仓库/发行包分发（保留署名与来源，作者异议时移除）。

## 从备份恢复

1. 把备份目录复制回本机任意路径（不要放在 U 盘上直接开发，避免占用与写入风险）。
2. 直接运行 `build\rasterbeat.exe` 可立即使用；重新构建执行 `cmake --preset default` 与 `cmake --build --preset default`。
3. 若需要保留原来的设置与用户导入谱面，把旧机的 `%APPDATA%\CookieTZH\RasterBeat\`（`settings.json`、`charts/`、`respacks/`）复制到新机同一位置。
4. 若 Git 远端不可用，备份中的 `.git/` 保留历史；在备份目录 `git log --oneline` 应能看到提交。

## 发布前检查

- [ ] U 盘根存在 `D:\RasterBeat\`，且已有 `icon/`、`assets/`、`respack/` 等内容未被改动。
- [ ] 本次新建了唯一时间戳文件夹，未覆盖旧备份。
- [ ] 文件数、字节数校验通过；关键文件 SHA256 一致；`backup-manifest.txt` 存在。
- [ ] 备份内 `build/rasterbeat.exe` 的 `--screenshot` 自检通过（或手工按上文命令得到 `[screenshot] OK`）；`build/` 内包含 `SDL3.dll`、`assets/`、`resources/` 与 Mesa DLL。
- [ ] `assets/presets/` 随仓库/发行包分发且保留署名与来源（作者异议时移除）；社区演示曲 `assets/charts/community-*` 未进入公开 Git 仓库。
- [ ] 备份目录不含个人隐私信息、聊天记录、临时截图或测试用户数据。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版；备份范围、脚本、校验与恢复步骤 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 备份范围纳入 6 首社区演示曲与选歌页截图；明确社区内容只随本地/备份保留 | lead |
| 2026-12-18 | v0.1.0dev3 | 资源包改为随仓库/发行包分发并保留署名；社区演示曲仍仅本地/U 盘备份；合并选歌页备份说明 | lead |

## 相关文档

- [主指引](../guide.md)
- [架构概览](./architecture.md)
- [素材来源与许可](../../assets/NOTICE-来源与许可.md)
