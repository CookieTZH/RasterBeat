# RasterBeat 文档地图

> [!NOTE]
>
> 适用版本 v0.2.0dev1 ｜ 更新 2026-12-19 ｜ 状态 稳定
>
> 本页是 `doc/` 的唯一入口。新增文档必须在本页登记；未创建的文档只在“规划中”列出，不提供死链。

## 从哪开始读

| 你是 | 读这条线 |
| :--- | :--- |
| 第一次打开仓库 | 根目录 [README.md](../README.md) → [主指引](./guide.md) |
| 想在这台电脑上玩一局 | [主指引](./guide.md) → [谱面格式参考](./reference/chart-format.md) |
| 想导入自己的音频与谱面 | [主指引](./guide.md) 的“导入社区谱面” → [谱面格式参考](./reference/chart-format.md) |
| 想搜谱、算本地 RKS 或和朋友联机 | [社区与联机指南](./guides/community-guide.md) → [主指引](./guide.md) 的“搜谱、本地 RKS、好友与联机” |
| 想换资源包皮肤 | [资源包指南](./guides/resource-pack-guide.md) → [素材来源与许可](../assets/NOTICE-来源与许可.md) |
| 想改引擎代码 | [架构概览](./dev/architecture.md) → [音频时钟决策记录](./adr/0001-audio-clock-source.md) |
| 想了解 Phigros 风格选歌界面 | [Phigros 风格选歌界面规格](./reference/phigros-web-ui-spec.md) → [选歌界面指引](./guides/song-select-guide.md) |
| 想了解下一阶段 Phira 风格 UI 对齐 | [Phira 界面对齐参考规格](./reference/phira-ui-spec.md) → [接口契约](../src/phi/README.md) |
| 想了解下一轮 UI 大调整 | [UI 大调整方案](./dev/ui-overhaul-plan.md) |
| 想了解三个开源参考项目的评估 | [外部项目评估](./dev/external-projects-review.md) |
| 想备份或恢复工作目录 | [备份与恢复](./dev/backup.md) |
| 想写或改文档 | [文档格式规范](./STYLE.md) → [文档模板](./templates/readme.md) |

## 文档清单

状态取值：`稳定` 可对外、`草稿` 结构未定、`待写` 只有标题、`已废弃` 见头部说明。

| 文档 | 类型 | 状态 | 最后更新 |
| :--- | :--- | :--- | :--- |
| [STYLE.md](./STYLE.md) | 格式规范 | 稳定 | 2026-12-16 |
| [guide.md](./guide.md) | 主指引 | 稳定 | 2026-12-19 |
| [community-guide.md](./guides/community-guide.md) | 专题指引 | 稳定 | 2026-12-19 |
| [song-select-guide.md](./guides/song-select-guide.md) | 专题指引 | 稳定 | 2026-12-19 |
| [resource-pack-guide.md](./guides/resource-pack-guide.md) | 专题指引 | 稳定 | 2026-12-18 |
| [chart-format.md](./reference/chart-format.md) | 参考手册 | 稳定 | 2026-12-18 |
| [phigros-web-ui-spec.md](./reference/phigros-web-ui-spec.md) | 参考手册（外部整理稿 + 实现说明） | 稳定 | 2026-12-18 |
| [phira-ui-spec.md](./reference/phira-ui-spec.md) | 参考手册（外部整理稿） | 草稿 | 2026-12-18 |
| [architecture.md](./dev/architecture.md) | 开发者文档 | 稳定 | 2026-12-19 |
| [backup.md](./dev/backup.md) | 开发者文档 | 稳定 | 2026-12-18 |
| [external-projects-review.md](./dev/external-projects-review.md) | 开发者文档 | 稳定 | 2026-12-18 |
| [chart-validation-report.md](./dev/chart-validation-report.md) | 开发者文档（验证报告） | 稳定 | 2026-12-18 |
| [ui-overhaul-plan.md](./dev/ui-overhaul-plan.md) | 开发者文档 | 草稿 | 2026-12-18 |
| [0001-audio-clock-source.md](./adr/0001-audio-clock-source.md) | 决策记录 | 已接受 | 2026-12-16 |
| [README.md](../README.md) | 项目门面 | 快照 | 2026-12-19 |
| [CHANGELOG.md](../CHANGELOG.md) | 版本记录 | 稳定 | 2026-12-19 |

素材与许可说明位于 [assets/NOTICE-来源与许可.md](../assets/NOTICE-来源与许可.md)；选歌模块的 API/数据/偏差说明位于 [src/phigros/README.md](../src/phigros/README.md)；资源包格式接入层说明位于 [src/respack/README.md](../src/respack/README.md)。三者不属于 `doc/` 的七类文档，但在素材、选歌与皮肤相关流程中作为必读入口。

`phigros-web-ui-spec.md` 是外部整理稿（保留原始章节与截图实测数值），入库时调整了标题层级与头部，并在文末追加“RasterBeat 实现说明”（实现位置、验收结果、与规格的偏差、已知限制）。它对应的选歌页已落地并作为默认启动页；操作见[选歌界面指引](./guides/song-select-guide.md)。`phira-ui-spec.md` 是另一条 Phira 线的参考，**当前构建尚未实现**；接口契约见 [src/phi/README.md](../src/phi/README.md)。

> [!NOTE]
>
> 本地/备份额外包含 6 首 Phira 社区演示曲与 2 张官方《Chronologika》验证谱（`assets/charts/community-*`，8 个目录，已 `.gitignore`）；公开 Git 仓库与发布包不包含它们。5 套社区资源包（`assets/presets/`）自 v0.1.0dev3 起随仓库与所有 dev 发行包分发（版权归作者，保留署名与来源），不再仅限本地。`doc/img/app/` 中选歌页/谱面库截图含社区曲画面，仅用于记录本地演示；公开 clone 只有 3 首原创演示曲。详见 [NOTICE](../assets/NOTICE-来源与许可.md)。

## 规划中的文档（未创建）

以下文档对应尚未实现的节点式玩法、编辑器与打包能力；当前构建不提供对应功能，因此不创建空文档，也不在正文链接它们。功能落地时按[格式规范](./STYLE.md)补齐并在上表登记。

| 文档 | 类型 | 状态 | 说明 |
| :--- | :--- | :--- | :--- |
| `doc/guides/chart-editor-guide.md` | 专题指引 | 待写 | 节点式谱面编辑器与时间轴 |
| `doc/guides/audio-sync-guide.md` | 专题指引 | 待写 | 延迟校准、音频对齐与录音 |
| `doc/guides/packaging-guide.md` | 专题指引 | 待写 | 谱面与资源打包为可运行作品 |
| `doc/reference/node-types.md` | 参考手册 | 待写 | 节点、引脚与连线模型 |
| `doc/reference/error-codes.md` | 参考手册 | 待写 | 统一错误码；当前错误为可读文本与日志 |
| `doc/dev/modules/` | 模块文档 | 待写 | 模块级接口与扩展点；当前由 [架构概览](./dev/architecture.md) 覆盖 |

## 目录职责

| 目录 | 放什么 | 不放什么 |
| :--- | :--- | :--- |
| `guides/` | 一条完整工作流，从打开软件到看到结果 | 单个字段的解释 |
| `reference/` | 字段、类型、默认值、错误码、格式定义 | 操作步骤 |
| `dev/` | 分层结构、模块职责、扩展点、测试点、备份与恢复 | 面向使用者的教程 |
| `adr/` | 一次设计取舍的完整理由 | 功能说明 |
| `img/` | 按模块分目录的截图与示意图；品牌图标位于 `img/icon.png`，当前构建截图位于 `img/app/` | 素材、演示资源、社区资源包贴图 |
| `archive/` | 旧版本整棵文档快照；当前尚无归档 | 仍在维护的内容 |
| `templates/` | 六类文档骨架 | 任何实例内容 |

## 写新文档的三步

1. 在 `doc/templates/` 选模板，复制到目标目录并按命名规则改名；文件名只使用小写字母、数字与短横线。
2. 填信息块与一句话范围声明，再写正文；文件内的字段最终归到 `reference/`，操作步骤归到 `guides/` 或 `guide.md`。
3. 过一遍 [提交前评审清单](./STYLE.md)，回到本页登记一行；未创建的文档只放进“规划中”，不要留下死链。

## 变更记录

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版文档地图与目录职责 | — |
| 2026-12-16 | v0.1.0-dev | 登记 v0.1.0-dev 已落地文档；未实现文档移入“规划中”，避免死链 | lead |
| 2026-12-17 | v0.1.0-dev.2 | 登记选歌指南、Phigros 选歌规格实现说明与 `src/phigros`；社区演示曲/截图边界说明 | lead |
| 2026-12-18 | v0.1.0dev3 | 合并 dev.2 选歌文档并同步修复批次；登记外部项目评估与 UI 大调整方案；资源包改为随仓库/发行包分发，社区曲仍本地-only | lead |
| 2026-12-19 | v0.2.0dev1 | 登记社区与联机指南；更新主指引/架构概览/选歌指南（搜谱、本地 RKS、好友与局域网、同机双打、`ctest` 10 组）；同步截图 `app-16..19`；Release 增单文件便携版说明 | lead |

## 相关文档

- [项目 README](../README.md)
- [主指引](./guide.md)
- [文档格式规范](./STYLE.md)
- [架构概览](./dev/architecture.md)
