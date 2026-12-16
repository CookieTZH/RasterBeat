# RasterBeat 文档地图

> [!CAUTION]
>
> 适用版本 v0.1.0-dev ｜ 更新 2026-12-16 ｜ 状态 快照
>
> 除格式规范外，下方清单中的文档仍在建设中，链接目标可能尚未创建。
>
> 本页是 `doc/` 的唯一入口。新增文档必须在本页登记，否则视为未交付。

## 从哪开始读

| 你是 | 读这条线 |
| :--- | :--- |
| 第一次打开仓库 | 根目录 [README.md](../README.md) → [主指引](./guide.md) |
| 想做出第一个可运行作品 | [主指引](./guide.md) → [谱面编辑指引](./guides/chart-editor-guide.md) |
| 想接入自己的音频与资源 | [音频对齐指引](./guides/audio-sync-guide.md) → [谱面格式参考](./reference/chart-format.md) |
| 想改引擎代码 | [架构概览](./dev/architecture.md) → [模块文档](./dev/modules/) → [决策记录](./adr/) |
| 想写扩展节点或插件 | [节点类型参考](./reference/node-types.md) → [模块文档](./dev/modules/) |

## 文档清单

状态取值：`稳定` 可对外、`草稿` 结构未定、`待写` 只有标题、`已废弃` 见头部说明。

| 文档 | 类型 | 状态 | 适用版本 | 最后更新 |
| :--- | :--- | :--- | :--- | :--- |
| [STYLE.md](./STYLE.md) | 格式规范 | 稳定 | v1.0 | 2026-12-16 |
| [guide.md](./guide.md) | 主指引 | 待写 | — | — |
| [chart-editor-guide.md](./guides/chart-editor-guide.md) | 专题指引 | 待写 | — | — |
| [audio-sync-guide.md](./guides/audio-sync-guide.md) | 专题指引 | 待写 | — | — |
| [packaging-guide.md](./guides/packaging-guide.md) | 专题指引 | 待写 | — | — |
| [node-types.md](./reference/node-types.md) | 参考手册 | 待写 | — | — |
| [chart-format.md](./reference/chart-format.md) | 参考手册 | 待写 | — | — |
| [error-codes.md](./reference/error-codes.md) | 参考手册 | 待写 | — | — |
| [architecture.md](./dev/architecture.md) | 开发者文档 | 待写 | — | — |

## 目录职责

| 目录 | 放什么 | 不放什么 |
| :--- | :--- | :--- |
| `guides/` | 一条完整工作流，从打开软件到看到结果 | 单个字段的解释 |
| `reference/` | 字段、类型、默认值、错误码、格式定义 | 操作步骤 |
| `dev/` | 分层结构、模块职责、扩展点、测试点 | 面向使用者的教程 |
| `adr/` | 一次设计取舍的完整理由 | 功能说明 |
| `img/` | 按模块分目录的截图与示意图 | 素材、演示资源 |
| `archive/` | 旧版本整棵文档快照 | 仍在维护的内容 |
| `templates/` | 六类文档骨架 | 任何实例内容 |

## 写新文档的三步

1. 在 `doc/templates/` 选模板，复制到目标目录并按命名规则改名。
2. 填信息块与一句话范围声明，再写正文；正文里的每个字段最终归到 `reference/`。
3. 过一遍 [提交前评审清单](./STYLE.md)，回到本页登记一行。

## 相关文档

- [文档格式规范](./STYLE.md)
- [主指引模板](./templates/guide.md)
- [项目 README 模板](./templates/readme.md)
