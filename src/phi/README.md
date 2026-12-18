# `src/phi/` —— 下一阶段 Phira 风格界面接口契约

> 状态：接口已归档、已通过 `g++ -std=c++20 -fsyntax-only` 检查；**当前构建未接入，不参与 CMake 目标**。

本目录的 8 个头文件是 `rb::phi` 命名空间的接口契约，来自外部整理稿 `phira-reverse/interfaces/`，配套规格见 [doc/reference/phira-ui-spec.md](../../doc/reference/phira-ui-spec.md)。

| 文件 | 职责 |
| :--- | :--- |
| `PhiUnits.hpp` | Phira 单位、视口/舞台、字号换算、缓动、颜色、触摸事件 |
| `PhiStyle.hpp` | 全站样式常量（颜色、圆角、阴影、时长、通用布局） |
| `PhiScene.hpp` | 场景栈、页面接口、Fader / SFader 转场、宿主与全局叠加层 |
| `PhiWidgets.hpp` | 画布与按钮/滚动/对话框/弹窗/消息条/标签页/表单/头像/加载控件 |
| `PhiScreens.hpp` | 主菜单、曲库、详情、加载、结算、设置、资源包、资料、章节界面 |
| `PhiGameView.hpp` | 玩法舞台、判定线/音符/打击特效、HUD、暂停与倒计时 |
| `PhiData.hpp` | 谱面条目、成绩、玩家、设置、Mod、资源包与数据访问 |
| `PhiAssets.hpp` | 图标、评级、Mod 图标、音效清单与加载接口 |

## 为什么当前没有接入

- 规格要求替换现有 Fluent 3 UI 层；当前 v0.1.0dev3 已交付 Fluent 3 桌面界面与默认 Phigros 风格选歌页（`src/phigros/`，独立于本契约线），本规格的全屏 Phira 场景栈替换属于下一阶段；UI 演进方向见 [UI 大调整方案](../../doc/dev/ui-overhaul-plan.md)。
- P0 之前还需要渲染器补齐：任意多边形填充、仿射斜切、离屏渲染目标、多边形/扇形裁剪、字体槽；当前渲染器只覆盖 `src/render/Renderer.hpp` 所列能力。
- 实施顺序见规格 §5.5 的 P0–P5；建议先补渲染器，再按 `PhiUnits → PhiStyle → PhiScene → PhiWidgets → 主流程界面 → 玩法 → 结算 → 周边界面` 推进。
- 版权：Phira 为 GPL-3.0，其图标、评级图、音符贴图、字体不得直接拷入；接口只列素材清单，素材需自行绘制或使用已授权资源。

## 当前能保证什么

- 头文件可独立通过语法检查：`g++ -std=c++20 -fsyntax-only -Isrc -Isrc/phi -Ithird_party/nlohmann src/phi/<File>.hpp`。
- 不改变现有构建与运行；`src/phi/` 不参与 `rasterbeat.exe` 和任何测试目标。
- 规格中的数值与源码行号引用保留在 `doc/reference/phira-ui-spec.md`；实现时按 P0–P5 分批替换，并同步更新 README 的“当前能力/路线图”。
