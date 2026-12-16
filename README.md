<!-- 根目录 README；图标位于 doc/img/icon.png -->

<div align="center">
  <p align="center">
    <img align="center" src="doc/img/icon.png" alt="RasterBeat 图标" width="200">
  </p>
  <h1 align="center">RasterBeat</h1>
  <p align="center">面向节奏游戏创作者的节点式玩法引擎 ｜ A node-based rhythm gameplay engine for creators</p>
</div>

> [!CAUTION]
>
> 适用版本 v0.1.0-dev ｜ 更新 2026-12-16 ｜ 状态 快照
>
> 部分能力仍在补齐，命令以当前构建为准。

本页说明 RasterBeat 的定位、核心能力与起步方式；字段、节点参数与错误码不在本页展开，统一从[文档地图](doc/README.md)进入。

## 了解 RasterBeat

RasterBeat 是一套以音频时钟驱动的节奏玩法引擎，面向需要自定义节奏玩法的创作者。玩法逻辑由节点与连线组成，谱面在时间轴上与音频、判定线对齐编辑，完成后可打包为可运行作品。

## 查看核心特性

#### 🎯 创作流程

- **节点式玩法：** 玩法逻辑由节点、引脚与连线组成，调整流程无须改写引擎代码。
- **谱面与音频同轴：** 在谱面编辑器中查看时间轴、判定线与音频波形，修改谱面时直接核对音频位置。
- **编辑到运行：** 谱面与配套资源经打包流程生成可运行作品。

#### 🎛 玩法扩展

- **Lua 谱面扩展：** 谱面扩展使用 Lua 编写，模板位于 `application/chart/custom/`。
- **节点模型可查：** 节点、引脚与连线构成玩法流程，节点类型集中登记在节点类型参考中。

#### ⚙️ 运行基础

- **音频时钟：** 时间推进以音频时钟为基准，谱面事件按音频位置触发。
- **依赖随仓库提供：** SDL3、miniaudio、nlohmann/json、miniz 与 stb 位于 `third_party/`。

## 浏览界面截图

当前快照尚未附带经过脱敏的界面截图；首个可运行构建发布后，本节补充谱面编辑器与打包流程的实际界面。

## 快速开始

构建与启动命令需按当前构建填写；下方命令块为结构示意，替换全部 `<...>` 占位后方可执行。

### 环境要求

下表列出需要与当前构建确认的环境要求。

| 项 | 版本 | 说明 |
| :--- | :--- | :--- |
| 操作系统 | `<目标平台>` | 填写实际验证过的平台与版本。 |
| 构建工具链 | `<工具链与版本>` | 填写构建脚本要求的编译器与构建工具。 |

### 获取与运行

```bash
git clone <仓库地址> RasterBeat
cd RasterBeat
<启动命令>
```

成功标志：`<启动后可见的界面或控制台输出>`。

### 从源码构建

```bash
<构建命令>
```

SDL3、miniaudio、nlohmann/json、miniz 与 stb 已位于 `third_party/`，构建前无需另行下载。

## 获取文档

按下表的用途进入对应入口。

| 文档 | 内容 |
| :--- | :--- |
| [文档地图](doc/README.md) | 七类文档的职责、阅读路线与登记表 |
| [文档格式规范](doc/STYLE.md) | 文档命名、骨架、表格、配图与评审清单 |
| [项目 README 模板](doc/templates/readme.md) | 本页对应的骨架 |

主指引、专题指引、参考手册与开发者文档仍在建设，完成后在文档地图登记。

## 浏览目录结构

以下目录树列出当前仓库的顶层内容；源码与资源目录在对应文件落地后补入。

```text
RasterBeat/
├─ third_party/        # SDL3、miniaudio、nlohmann/json、miniz、stb
├─ doc/                # 文档地图、格式规范、模板与配图
└─ README.md
```

## 查看三方依赖

下表列出 `third_party/` 中随仓库提供的依赖及其用途。

| 依赖 | 用途 | 主页 |
| :--- | :--- | :--- |
| SDL3 | 窗口、输入与平台适配 | [SDL](https://www.libsdl.org/) |
| miniaudio | 音频设备与播放 | [miniaudio](https://github.com/mackron/miniaudio) |
| nlohmann/json | JSON 解析与序列化 | [nlohmann/json](https://github.com/nlohmann/json) |
| miniz | 压缩与解压 | [miniz](https://github.com/richgel999/miniz) |
| stb | 图像读写与字体栅格化 | [stb](https://github.com/nothings/stb) |

## 参与贡献

提交前先阅读[文档格式规范](doc/STYLE.md)，文档改动按第 12 节评审清单自检。玩法、谱面格式或公开接口的改动，需随代码同批更新 `doc/reference/` 或 `doc/dev/` 下的对应文档。

## 查看许可说明

本项目许可证尚未确定，仓库暂无 `LICENSE`。许可证名称与商用范围确定后，本节补充许可证名称、可用范围和 `LICENSE` 链接。第三方依赖的许可证文本位于 `third_party/licenses/`。

## 发布前核对

发布前逐项确认以下内容。

- [ ] 仓库地址、支持平台、工具链、构建与启动命令已按当前构建填写，`<...>` 占位已全部替换。
- [ ] `LICENSE` 已加入仓库，许可证名称与“查看许可说明”一节一致。
- [ ] 界面截图与主指引、专题指引、参考手册、开发者文档已补齐，并在文档地图登记。
- [ ] 图标与截图位于 `doc/img/`，截图不含个人信息。
- [ ] 仓库徽章与 Star 历史已按实际仓库地址补充。
- [ ] 源码与资源目录已落地，本文目录树已同步更新。
- [ ] 所有站内链接可点，本页与文档地图的适用版本一致。

## 变更记录

下表记录本页变更。

| 日期 | 版本 | 修改内容 | 作者 |
| :--- | :--- | :--- | :--- |
| 2026-12-16 | v0.1.0-dev | 首版，按 README 模板与文档格式规范起草 | — |

## 相关文档

- [文档地图](doc/README.md)
- [文档格式规范](doc/STYLE.md)
- [项目 README 模板](doc/templates/readme.md)
