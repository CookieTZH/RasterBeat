# RasterBeat Phira 界面对齐参考规格

> [!NOTE]
>
> 适用版本 v0.1.0-dev.2 ｜ 更新 2026-12-17 ｜ 状态 草稿
>
> 对应代码 `src/phi/`（接口契约；当前构建尚未接入）

本文是 Phira 界面与玩法表现的逆向规格，供下一阶段“Phira 风格 UI 对齐”使用；当前 v0.1.0-dev 构建仍是 Fluent 3 桌面界面，本文描述的目标界面**尚未实现**。原始整理稿来自外部交付 `phira-reverse/`，数值逐条引用自 `D:\RasterBeat\ref\phira`（commit `74a449077a309a73dec6fc2678f04d3787cad8af`）；本页保留原章节编号，仅将标题层级下移一级以符合文档规范。

## 使用边界

- `src/phi/` 下 8 个头文件是 `rb::phi` 的接口契约，已通过 `g++ -std=c++20 -fsyntax-only` 检查；**尚未加入 CMake 构建**，不参与当前可执行文件。
- 实施顺序按[分阶段实施](#55-分阶段实施)的 P0–P5：P0 基础层 → P1 主流程界面 → P2 玩法画面 → P3 结算 → P4 周边界面 → P5 打磨。
- 规格要求替换现有 Fluent 3 UI 层；当前构建保留 Fluent 3，是第一步里程碑的已验收界面。该替换属于下一阶段，不在 v0.1.0-dev 内。
- 渲染器缺口（任意多边形、仿射斜切、离屏渲染目标、多边形/扇形裁剪、字体槽）需要在 P0 前补齐；当前渲染器仅覆盖 `src/render/Renderer.hpp` 所列能力。
- 版权：Phira 为 GPL-3.0；其图标、评级图、音符贴图、字体不得直接拷入仓库；接口只列清单，素材需自行绘制或使用已授权素材。当前仓库不包含 Phira 素材。

---
## Phira 界面逆向规格（给 RasterBeat / DeepSeek 的实现依据）

> 逆向对象：Phira（TeamFlos/phira，Rust），引擎层 `prpr`，界面层 `phira`
> 源码副本：`D:\RasterBeat\ref\phira`（commit `74a449077a309a73dec6fc2678f04d3787cad8af`，main，2026-12-16 克隆）
> 本文所有数值均来自该版本源码，标注形式为 `路径:行号`（相对 `D:\RasterBeat\ref\phira`），便于核对。

---

### 0. 这份文档解决什么问题

RasterBeat 目前的 UI 是「Fluent 3 桌面应用」样式：逻辑像素、左上角原点、侧边栏 + 页面 + 对话框。它能跑，但完全不像音游。Phira 这类 phi 系游戏的界面是另一套范式：

| 维度 | RasterBeat 现状 | Phira（目标） |
|---|---|---|
| 坐标 | 逻辑像素，左上原点 | 归一化单位，屏幕中心原点，`x∈[-1,1]` |
| 背景 | 纯色窗口 | 整屏插画/模糊插画 + 半透明黑层 |
| 控件 | Fluent 按钮/列表/对话框 | 圆角贴图按钮 + 3D 倾斜 + 阴影 + 平行四边形 |
| 导航 | 侧边栏切换页面 | 场景栈（压栈/出栈/叠加）+ 0.35s 黑场 |
| 文字 | 11–14px 段落 | 相对屏宽的大字号（0.4–1.4） |
| 玩法 | 16:9 舞台放在窗口里 | 全屏 letterbox 舞台 + 贴图音符 + 打击特效 + 粒子 |

**要改的是整个 UI 层的范式，不是调色。** 本文档给出可以直接照着写代码的规格：坐标体系、样式常量、组件行为、逐界面布局、动效时序、玩法渲染规则。配套的 `interfaces/*.hpp` 把这些规格固化成 C++ 接口（命名空间 `rb::phi`），实现时以接口为准、以本文为细节依据。

#### 交付物

| 文件 | 内容 |
|---|---|
| `PHIRA_UI_SPEC.md` | 本文档 |
| `interfaces/PhiUnits.hpp` | 坐标系、文本度量、缓动、颜色工具 |
| `interfaces/PhiStyle.hpp` | 样式常量（颜色 / 圆角 / 时长 / 布局矩形） |
| `interfaces/PhiScene.hpp` | 场景与页面接口、场景栈、转场 |
| `interfaces/PhiWidgets.hpp` | 画布与控件接口（按钮/文本/滚动/对话框/弹窗/消息/标签页/滑块/加载） |
| `interfaces/PhiScreens.hpp` | 各界面接口（主菜单/曲库/详情/加载/玩法/结算/设置/资源包/资料/章节） |
| `interfaces/PhiGameView.hpp` | 玩法画面渲染接口（背景/判定线/音符/打击特效/粒子/HUD/暂停） |
| `interfaces/PhiData.hpp` | 数据模型（谱面信息/成绩/资源包/配置/Mod） |
| `interfaces/PhiAssets.hpp` | 资源清单与加载接口（图标/评级/音符贴图/字体/音效） |

#### 使用顺序建议

1. 先读 §1（全局约定）和 §2（组件），这两章决定所有界面的写法。
2. 再读 §3 逐界面规格；每个界面都有「布局表」，照抄坐标即可。
3. §4 是玩法画面，§5 是与现有 harness 的对接与改造顺序，§6 是资源清单与源码索引。

#### 版权提醒

Phira 以 GPL-3.0 发布，其美术资源（图标、评级图、音符贴图、字体）是各自作者的劳动成果。本文只**描述**其形状、尺寸与用法，接口文件只列**清单**，不包含任何 Phira 代码或素材。实现时必须自己绘制图标与贴图（或使用明确授权的素材），不要把 `ref/phira/assets` 里的文件直接拷进产品。

---

### 1. 全局约定

#### 1.1 坐标系（Phira 单位）

所有 UI 都在「Phira 单位」下布局，屏幕中心是原点，x 向右、y 向下。

```
x ∈ [-1, 1]            1 单位 = 屏宽 / 2 像素
y ∈ [-top, top]        top = 视口高 / 视口宽（16:9 时 top = 0.5625）
屏幕矩形 screen_rect = (-1, -top, 2, 2·top)
```

- `top` 随窗口宽高比变化，**所有纵向坐标都要写成 `-top + 常量` 或 `top - 常量`**，这样适配任意宽高比。
- 单位与像素换算（对接 harness 的 `rb::Rect` 逻辑像素）：

  \[
  px = (x + 1)\cdot \frac{W}{2},\qquad py = (y + top)\cdot \frac{W}{2}
  \]

  反算：\(x = \dfrac{px}{W/2}-1,\ y = \dfrac{py}{W/2}-top\)。
- UI 铺满整个窗口，**不做 letterbox**（`prpr/src/ui.rs:653` `Ui::new`：2D 相机 `zoom=(1, -W/H)`，即 `top = H/W`）。
- 只有玩法舞台做 letterbox：舞台宽高比 = `min(谱面宽高比, 窗口宽高比)`（默认 16:9），居中；舞台内 `top = 1 / 宽高比`（`prpr/src/core/resource.rs:426-470` `Resource::update_size`）。

来源：`prpr/src/ui.rs:640-700`（Ui 与相机）、`prpr/src/ext.rs`（`screen_aspect`、`RectExt`）。

#### 1.2 矩形运算

Phira 的 `Rect { x, y, w, h }` 常用方法（`prpr/src/ext.rs`）：

| 方法 | 含义 |
|---|---|
| `right()` / `bottom()` / `center()` | `x+w` / `y+h` / `(x+w/2, y+h/2)` |
| `feather(d)` | 四边各外扩 `d`（负数为内缩），返回新矩形 |
| `nonuniform_feather(dx, dy)` | 横向外扩 `dx`、纵向外扩 `dy` |
| `rounded(r)` | 生成圆角矩形路径 |
| `contains(pt)` | 命中测试 |

#### 1.3 文本度量

文本由 `Ui::text(...)` 链式构造，参数与含义（`prpr/src/ui/text.rs`）：

| 参数 | 含义 |
|---|---|
| `pos(x, y)` | 锚点位置（单位坐标） |
| `anchor(ax, ay)` | 锚点：`(0,0)`=左上，`(1,1)`=右下，`(0.5,0.5)`=中心 |
| `size(s)` | **字号**：像素字号 = `0.04 · s · 屏宽`（`text.rs`：`scale = 0.04 * size * viewport.width`） |
| `color(c)` | 文字颜色 |
| `max_width(w)` | 超出后水平压缩（不换行）；配合 `multiline()` 时为自动换行宽度 |
| `multiline()` | 按 `max_width` 折行，返回矩形高度为总行高 |
| `no_baseline()` | 关闭基线对齐：y 视为行顶而不是基线 |
| `draw()` / `measure()` / `draw_using(font)` | 绘制 / 只测量 / 用指定字体绘制 |

**基线规则（容易写错）**：默认 `y` 是**基线**，不是顶也不是中心。要「垂直居中于某行」时用 `anchor(_, 0.5).no_baseline()`；要「标题顶对齐」时直接 `pos(x, y)` 不加 `no_baseline`。

字号换算示例（屏宽 1920）：

| size | 像素字号 | 用途 |
|---|---|---|
| 0.35 | 27px | 次要说明、设置项副标题 |
| 0.4 | 31px | 正文、COMBO 标签 |
| 0.5 | 38px | 常规标签、按钮文字 |
| 0.6 | 46px | 列表项标题、分数 |
| 0.7 | 54px | 首页按钮文字、加载卡片曲名 |
| 1.0 | 77px | 连击数字、倒计时 |
| 1.2 | 92px | 页面标题、谱面名、结算分数 |
| 1.4 | 108px | 章节标题、角色名 |

三种字体（`phira/src/lib.rs:250-255`、`phira/src/page.rs:460-475`）：

| 字体 | 文件 | 用途 |
|---|---|---|
| 默认 | `font.ttf` | 所有普通文字（带 fallback 字体链，处理中文） |
| 粗体 | 用户可替换的 `bold.ttf` | 页面标题、强调 |
| PGR 数字体 | `phigros.ttf` | 分数、连击数、结算数字、倒计时（7 位定宽数字） |

#### 1.4 颜色约定

| 名称 | 取值 | 用途 |
|---|---|---|
| `semi_black(a)` | `rgba(0,0,0,a)` | 卡片底、遮罩、渐变 |
| `semi_white(a)` | `rgba(255,255,255,a)` | 次要文字、图标着色 |
| `Ui::background()` | `#2A323C` | 输入框、对话框窗口底色（`prpr/src/ui.rs:985`） |
| `Ui::accent()` | `#2196F3` | 选中态、滑块圆点（`prpr/src/ui.rs:981`） |
| 选中蓝 | `rgb(30,136,229)` | 歌曲卡片选中描边（`phira/src/charts_view.rs:513`） |
| 等级色 | `rgb(70,155,255)` | 歌曲卡片上的难度标签（由等级字符串哈希到色相，见 `charts_view.rs`） |
| 白色 / 黑色 | `#FFFFFF` / `#000000` | 主文字、选中标签 |

常用透明度：`0.4`（卡片底/未选标签）、`0.5`（对话框底）、`0.55`（详情页背景压暗）、`0.6`（遮罩、次要文字）、`0.8`（强调副文字）。

#### 1.5 绘制栈

绘制是「立即模式 + 变换栈」，绘制顺序即层级：

1. `ui.scope(|ui| { ui.dx(..); ui.dy(..); ... })` —— 平移作用域。
2. `ui.alpha(a, |ui| ...)` —— 整组内容乘以透明度。
3. `ui.scissor(rect, |ui| ...)` —— 矩形裁剪；`clip_rounded_rect(rect, radius, ...)` 圆角裁剪；`clip_sector` 扇形裁剪。
4. 3D 倾斜（`phira/src/threed.rs`）：按钮绕 x/y 轴倾斜，指针在按钮上时倾斜角 0.08 rad，0.2s 跟随（插值到指针偏移），指针离开回到 0。

#### 1.6 动效约定

全站几乎只用一种缓动：**ease-out cubic** `p' = 1 - (1-p)^3`；少数用 ease-out quart `(1-p)^4`、ease-in cubic `p^3`。

| 场景 | 时长 | 曲线 | 来源 |
|---|---|---|---|
| 按钮按下/抬起 | 0.2s | 线性插值 | `prpr/src/ui.rs` `DRectButton::TIME` |
| 页面切换（页栈内） | 0.7s，位移 0.2 单位 | ease-out cubic，元素错峰 0.04s | `phira/src/page.rs` `Fader` |
| 场景切换（黑场） | 0.35s | 线性淡入淡出 | `phira/src/page.rs` `SFader` |
| 弹窗出现 | 0.4s，位移 0.04 | ease-out cubic | `phira/src/popup.rs` |
| 消息条滑入 | 0.8s | ease-out cubic | `prpr/src/ui/billboard.rs` |
| 歌曲卡片放大进详情 | 0.4s | ease-out quart | `phira/src/charts_view.rs` |
| 玩法 HUD 入场 | 0.7s，位移 0.4 | ease-out cubic | `prpr/src/scene/game.rs` `BEFORE_TIME` |
| 结算分数滚动 | 0.2s/位，位间延迟 0.05s | ease-out cubic | `prpr/src/scene/ending.rs` |

所有动效都受「减少动态效果」开关控制：开启时 `transit_time()` 返回 `None`，动效直接跳到终态（`phira/src/charts_view.rs:56-62`、`phira/src/scene/song.rs:70-90`）。

#### 1.7 输入模型

- 触摸/鼠标事件：`Started / Moved / Stationary / Ended / Cancelled`，带 `id` 与单位坐标位置。
- **按钮触发规则**：必须在按钮内 `Started`；`Moved` 移出矩形即取消；`Ended` 时仍在矩形内才算点击（`prpr/src/ui.rs` `RectButton::touch`）。声音：普通按钮 `button.ogg`，大按钮 `button_large.ogg`，列表切换 `switch.ogg`。
- **长按**：按住 0.5s 且期间移动不超过 0.02 单位才成立（`prpr/src/ui.rs` `LongTouch`）。歌曲卡片长按弹出操作菜单。
- **键盘**：游戏内 `Space` 暂停/继续；`Left` 回退 1s、`Right` 前进 5s（仅调试/键盘模式）；`Q` 或 `Esc` 退出。

#### 1.8 场景栈与导航

引擎是「场景栈」（`prpr/src/scene.rs`）：

| `NextScene` | 语义 |
|---|---|
| `None` | 保持当前场景 |
| `Pop` / `PopN(n)` | 弹出栈顶 / 弹出 n 层 |
| `PopWithResult(r)` / `PopNWithResult(n, r)` | 弹出并把结果交给下层场景的 `on_result` |
| `Exit` | 退出程序 |
| `Overlay(scene)` | **叠加**：下层场景暂停（不绘制），新场景画在上面 |
| `Replace(scene)` | 替换栈顶 |

场景生命周期：`enter` → `update/render` 循环 →（被叠加时 `pause` / 恢复时 `resume`）→ `next_scene()` 声明去向。

**全局叠加层**（任何场景之上）：右上角消息条（Billboard）、对话框（Dialog）、全屏加载（full_loading）。

**导航图**：

```
启动
 └─ MainScene（根：条纹背景 + 页栈 + 标题 + 返回键 + BGM）
     ├─ HomePage（主菜单）
     │    ├─ [开始游戏] ──────────────► LibraryPage（曲库）
     │    ├─ [活动] ─────────────────► EventScene
     │    ├─ [资源包] ───────────────► RespackPage
     │    ├─ [设置] ─────────────────► SettingsPage
     │    ├─ [消息] ─────────────────► MessagePage
     │    └─ [头像] ─────────────────► ProfileScene
     ├─ LibraryPage
     │    ├─ 标签页：本地 / 排行 / 热门 / 收藏 …
     │    ├─ 歌曲卡片单击 ───────────► SongScene（谱面详情）
     │    ├─ 歌曲卡片长按 ───────────► Popup 操作菜单
     │    └─ 搜索 / 排序 / 筛选 / 多选 ─► Popup + 输入框
     ├─ SongScene
     │    ├─ 右上工具条 ─────────────► 侧栏面板（信息 / Mod / 排行 / 编辑）
     │    ├─ [开始] ─────────────────► LoadingScene ─► GameScene
     │    └─ [返回] ─────────────────► 回 LibraryPage（卡片缩回动画）
     ├─ GameScene（Overlay 在 LoadingScene 之上）
     │    ├─ 暂停 ──► 暂停面板（返回 / 重试 / 继续）
     │    └─ 曲终 ───────────────────► EndingScene（Overlay）
     └─ EndingScene
          ├─ [继续] ─────────────────► 回到 SongScene（黑场）
          └─ [重试] ─────────────────► 重新进入 GameScene
```

BGM：进入叠加场景时暂停并加低通滤波（`lowpass = 0.95`），返回时恢复（`phira/src/scene/main.rs`）。

---
### 2. 组件规格

所有组件都在 Phira 单位下工作，输入是 `Touch` 事件，输出是绘制调用。下面按「用途 → 行为 → 数值」描述；数值全部是源码里的常量。

#### 2.1 阴影（rounded_rect_shadow）

`prpr/src/ui/shadow.rs:46-91`。配置 `ShadowConfig { elevation, radius, base }`，默认值：

| 字段 | 默认 | 含义 |
|---|---|---|
| `radius` | 0.005 | 与被投影矩形的圆角一致 |
| `elevation` | 0.005 | 模糊/扩散半径；绘制矩形向外扩 `3 × elevation` |
| `base` | 0.7 | 阴影不透明度（会再乘以当前 `ui.alpha`） |

阴影是圆角矩形的高斯近似着色器，实现时可用「外扩矩形 + 模糊 + 偏移」近似，视觉上只需保证：贴图按钮、卡片、弹窗、对话框有柔和投影。

#### 2.2 立体按钮（DRectButton）—— 全站最重要的控件

`prpr/src/ui.rs:296-460`。歌曲卡片、首页大按钮、列表右侧工具按钮、资源包条目、结算按钮都用它。

**行为**

- 按下：整体缩放到 0.96，阴影 `elevation` 随按下进度 `p` 变化，按钮下沉 `(1-p)·0.004`。
- 动画时长 0.2s（线性插值进度）。
- 松开在矩形内 → 触发；移出 → 取消。
- 触发时播放 `button.ogg`（大按钮 `button_large.ogg`）。
- 可选 3D 倾斜（首页按钮，见 §2.14）。

**默认外观**：`radius = 0.005`、`elevation = 0.005`、`base = 0.7`、`delta = -0.006`（按下时的额外位移）。

**三种绘制变体**

| 变体 | 外观 |
|---|---|
| `render_shadow(ui, r, t, \|ui, path\| ...)` | 只画阴影与按钮形状路径，内容由回调填充（贴图、半透明底等） |
| `render_text(ui, r, t, text, size, chosen)` | 文字按钮：未选 = `semi_black(0.4)` 底 + 白字；选中 = 白底 + `rgb(0.3,0.3,0.3)` 深字；文字居中 |
| `render_text_left(ui, r, t, text, size, chosen)` | 同上，文字左对齐（内边距 0.02） |

**文本按钮的尺寸换算**：`render_text` 的矩形通常由文字测量结果外扩得到，例如列表项 `r.feather(0.024)`（`phira/src/page/library.rs:1586-1592`）。

#### 2.3 简单按钮（RectButton）与长按

`prpr/src/ui.rs:200-260`。只做命中与长按，不画任何东西（内容自绘），常用于图标按钮、返回键。

- 命中规则见 §1.7。
- `LongTouch`：按住 0.5s、移动不超过 0.02 单位成立。

#### 2.4 文本

见 §1.3。补充两条实现要点：

- `measure()` 必须返回与 `draw()` 完全一致的包围盒（列表、弹窗、自动宽度都依赖它）。
- `multiline()` 按字符折行（中日韩逐字、西文按词），行高 = 字号 × 1.0 左右（Phira 用字体自身 ascent/descent）。

#### 2.5 滚动容器（Scroll）

`prpr/src/ui/scroll.rs`。**不画滚动条**，靠惯性 + 弹性回弹。

| 常量 | 值 | 含义 |
|---|---|---|
| `THRESHOLD` | 0.03 | 手指移动超过 0.03 单位才算拖动（否则算点击） |
| `WHEEL_STEP` | 0.1 | 鼠标滚轮每格滚动量 |
| `Scroller::EXTEND` | 0.33 | 越界弹性范围 |
| 摩擦 | `speed *= 0.5^(dt/0.4)` | 松手后速度衰减 |
| 回弹 | `speed = -offset × 4` | 越界时以刚度 K=4 拉回 |
| 滚到指定位置 | `speed = (target - offset) × 4` | `goto` |

绘制：`scroll.render(ui, |ui| (内容宽, 内容高))`，内容自动平移 `-offset` 并按容器矩形裁剪（默认矩形 scissor，`ClipType::Clip` 时为圆角裁剪）。

#### 2.6 对话框（Dialog）

`prpr/src/ui/dialog.rs`。全屏遮罩 `rgba(0,0,0,0.6)` + 居中窗口。

| 项 | 值 |
|---|---|
| 窗口宽度 | `2 × 0.5 = 1.0` 单位（`WIDTH_RADIO = 0.5`） |
| 最大高度 | `2·top × 0.7`（`HEIGHT_RATIO = 0.7`），超出则内部滚动 |
| 圆角 | 0.01 |
| 窗口底色 | `Ui::background()` `#2A323C` |
| 内边距 | 0.02 |
| 按钮行高 | 0.09，按钮间距 0.02，贴窗口底边 |
| 标题 | 粗体 `size 0.95` |
| 正文 | `size 0.5`，多行 |
| 按钮文字 | `size 0.5`，选中项白底深字，否则背景色底白字 |
| 可选倒计时 | 按钮上显示剩余秒数，倒计时结束前不可点 |

#### 2.7 弹出菜单（Popup）

`phira/src/popup.rs`。右键菜单 / 长按菜单 / 排序筛选菜单。

| 项 | 值 |
|---|---|
| 底色 | `Ui::background()`，圆角 0.01 |
| 阴影 | `radius 0.01`、`elevation 0.01` |
| 行高 | 0.1 |
| 文字 | `size 0.6`，左内边距 0.024，垂直居中（`no_baseline`） |
| 分隔线 | `semi_white(0.7)`，高 0.002，左右各缩进 0.02 |
| 选中行 | `semi_black(0.4)`，行矩形内缩 0.007 |
| 出现动效 | 0.4s，位移 0.04，ease-out cubic |
| 自动避让 | 超出屏幕时向内收（`auto_adjust` 区域默认屏幕内缩 0.03 / 0.05） |

典型位置：图标按钮正下方偏左 `Rect(r.x - 0.28, r.bottom() + 0.02, r.w + 0.28, 行数×0.1)`，最多 5 行。

#### 2.8 消息条（Billboard）

`prpr/src/ui/billboard.rs`。右上角堆叠的轻量提示，用于「已收藏 / 导入完成 / 网络错误」。

| 项 | 值 |
|---|---|
| 位置 | 右上角，右边缘 `x = 1 - 0.02`，顶边 `y = -top + 0.02` |
| 条高 / 行距 | 0.1 / 0.12 |
| 文字 | `size 0.64`，右对齐，最大宽 0.8 |
| 左侧图标块 | 宽 = 条高，白色 α0.4 底，图标内缩 0.02 |
| 底部进度条 | 高 0.01，白色 α0.3，随剩余时间缩短 |
| 颜色 | Info `rgb(0.16,0.71,0.96)`、Warn `rgb(1,0.66,0.15)`、Ok `rgb(0.4,0.73,0.42)`、Error `rgb(0.96,0.26,0.21)` |
| 滑入 / 滑出 | 0.8s，ease-out cubic（滑入 `(1-p)^3`、滑出 `1-(1-p)^3`） |
| 默认停留 | 2s |
| 堆叠移动 | 新消息出现时旧消息下移，指数平滑（半衰期 0.1s） |

#### 2.9 左侧标签页（Tabs）

`phira/src/tabs.rs`。曲库、设置都用它，是「phi 系」最典型的布局：左侧一列竖排标签，右侧内容区。

| 项 | 值 |
|---|---|
| 标签位置 | 第 0 项 `(-0.92, -top + 0.18, 0.2, 0.11)`，每项下移 0.125（`prpr/src/ui.rs:1241` `tab_rects`） |
| 未选 | `semi_black(0.4)` 底 + 白字，`size 0.5` 居中 |
| 选中 | 白底圆角（半径 0.008）+ 阴影（`base 0.5`）+ `rgb(0.3,0.3,0.3)` 深字 |
| 指示器 | 白色圆角块在标签间滑动，0.24s / 0.35s |
| 内容区 | `content_rect = (-0.7, -top + 0.15, 1.67, 2·top - 0.18)`（`prpr/src/ui.rs:1249`） |
| 内容区外观 | 圆角 0.005，`semi_black(0.4)` 底，矩形裁剪 |
| 切换动效 | 0.4s 交叉淡入 + 0.06 位移 |

#### 2.10 滑块

两种，分别用于不同场合。

**带加减按钮的粗滑块**（玩法练习模式的变速、歌曲卡片难度选择等，`prpr/src/ui.rs:493-619`）

| 项 | 值 |
|---|---|
| 滑块圆半径 | 0.028 |
| 拖动阈值 | 0.05 |
| 轨道线宽 | 0.02；已填充段 = 背景色 α0.8，未填充段 = `semi_white(0.8)` |
| 加/减按钮 | 0.026 方块，位于轨道两端外 0.04 |
| 标签 | `size 0.6`，右对齐于减按钮左侧 |

**细滑块**（设置页音量/偏移，`prpr/src/ui.rs:1065-1100`）

| 项 | 值 |
|---|---|
| 标签 | `"{名称}: {值:.3}"`，`size 0.4` |
| 轨道 | 白色线宽 0.004，长 0.3 |
| 圆点 | 半径 0.015，`accent` 色 |
| 加/减按钮 | 0.05 方块，圆角 0.008，背景色底，符号 `size 0.4` |

#### 2.11 复选框与输入框

- **复选框**（`prpr/src/ui.rs:1014-1040`）：0.05 方块、圆角 0.01；选中时填充 `accent`；文字在 `x = 0.08`，`size 0.47`。
- **输入框**（`prpr/src/ui.rs:1038-1060`）：标签右对齐 `size 0.47`；输入区是一个圆角按钮（背景色底），文本左内边距 0.02。

#### 2.12 加载转圈与全屏加载

`prpr/src/ui.rs:1160-1260`。

| 项 | 值 |
|---|---|
| 转圈 | 半径 0.05，线宽 0.012；弧长比例 `LOADING_SCALE = 0.74` 伸缩、转速 `ROTATE_SPEED = 4.1`、弧长变化速度 `CHANGE_SPEED = 3.5` |
| `ui.loading(x, y, t, color, params)` | 小转圈（半径/线宽可覆盖，如 0.027 / 0.007） |
| `ui.full_loading(text, t)` | 全屏 `semi_black(0.6)` + 中心转圈（位置 `(0, -0.03)`）+ 文案 `size 0.6`（位置 `(0, 0.05)`） |
| `ui.full_loading_simple(t)` | 只有遮罩与转圈 |

#### 2.13 头像

`prpr/src/ui.rs:1150`：圆形裁剪贴图 + 阴影 + 白色描边（线宽 0.004）。半径常见 0.05（列表/资料卡）、0.12（个人资料页大头像）。

#### 2.14 3D 倾斜

`phira/src/threed.rs`：按钮绕 x/y 轴倾斜，最大倾角 0.08 rad，指针在按钮上时按指针相对中心的偏移插值，0.2s 跟随。首页「开始游戏」按钮、角色信息卡、章节卡片使用。实现建议：把按钮内容渲染到离屏纹理，再以透视投影绘制；没有条件时可用「按压缩放 + 阴影」替代，但倾斜是 phi 系观感的关键，建议保留。

#### 2.15 页面转场（Fader）与场景黑场（SFader）

`phira/src/page.rs:238-420`。

- **Fader**（页栈内切换）：

  | 参数 | 值 |
  |---|---|
  | 时长 | 0.7s |
  | 位移 | 0.2 单位（新页从下方滑入，旧页向上滑出） |
  | 缓动 | ease-out cubic |
  | 错峰 | 同一批元素依次延迟 0.04s（`DELTA`） |

  页面标题（`render_title`）：粗体 `size 1.2`，**逐字绘制**、字间距 0.012，起点 `x = -0.87`，y 为返回键中心；带矩形裁剪，随进度 `progress × 1.6` 滑动。

- **SFader**（场景切换）：黑色全屏，0.35s 淡入 → 切换 → 淡出。

#### 2.16 背景处理

| 用途 | 做法 | 来源 |
|---|---|---|
| 通用背景 | `draw_background(tex)`：图片按「裁剪居中」铺满 + `semi_black(0.3)` 压暗 | `prpr/src/scene.rs` |
| 主场景背景 | `background.jpg` + STRIPE 着色器（斜向流动条纹，白色 +7%） | `phira/src/scene/main.rs` |
| 详情/结算背景 | 高斯模糊后的插画铺满 + `semi_black(0.55)` / `semi_black(0.3)` | `phira/src/scene/song.rs:2693-2694`、`ending.rs` |
| 主题色 | 从插画主色提取（color thief），用于加载卡片底色 | `prpr/src/scene/loading.rs` |

---
### 3. 界面规格

每个界面按「职责 → 布局表 → 交互 → 动效」描述。布局表里的坐标都是 Phira 单位（见 §1.1），`top` = 视口高/宽。

#### 3.1 MainScene（根场景）

`phira/src/scene/main.rs`。整个游戏只有一个根场景，它持有「页栈」和共享状态。

**绘制顺序**（`main.rs:759-839`）

1. 背景：`background.jpg` 铺满 + STRIPE 着色器（斜向流动条纹）。
   - 着色器参数：条纹法向角 0.66 rad，周期 0.02，带宽 0.012，叠加白色 7%；时间 `t = (real_time × 0.025) mod 2π`（`main.rs:893-910`）。
2. 页面内容：转场中同时绘制旧页（位移取反 ×0.6）与新页。
3. 页面标题：粗体 `size 1.2`，逐字绘制，字间距 0.012，起点 `x = -0.87`，y 为返回键中心，带裁剪（`phira/src/page.rs` `Fader::render_title`）。
4. 返回键：仅当页栈深度 ≥ 2 时显示，位置 `back_rect = (-0.97, -top + 0.04, 0.08, 0.08)`；从二级页返回时随进度下滑淡入。
5. `page.render_top()`：页面自己的最上层内容（转场动画、弹窗、加载遮罩）。
6. 全屏加载（导入谱面等）。

**页面接口**（`phira/src/page.rs:49-110`）

| 方法 | 语义 |
|---|---|
| `label()` | 页面标题文字 |
| `enter()` / `exit()` | 进栈 / 出栈 |
| `touch(touch, state)` | 输入，返回是否消费 |
| `update(state)` | 逻辑 |
| `render(ui, state)` | 页面主体（受 Fader 转场控制） |
| `render_top(ui, state)` | 最上层（不受转场控制） |
| `next_page()` | 声明页栈操作：`None / Pop / Overlay(page)` |
| `next_scene()` | 声明场景操作（见 §1.8） |

**BGM**：页栈切换不影响；任何 `next_scene` 非空时 BGM 0.5s 淡出（`main.rs:842-858`）。

#### 3.2 HomePage（主菜单）

`phira/src/page/home.rs`。标题文字为「PHIRA」。

**布局**

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 角色立绘 | `(-1 + 0.14·cp, -top + 0.12, 1.0, 1.7)`，裁剪居中 | 0.5s 淡入并上移 0.05；`cp` 为「角色面板展开度」 |
| 开始游戏按钮 | `(0, -0.33, 0.83, 0.45)`，3D 倾斜 | `semi_black(0.4)` 底；内部铺一张谱面插画（随机谱面），左侧水平渐变 `semi_black(0.7) → 透明`（宽 0.6）；文字「开始」`size 1.0` 于 `(x+0.04, y+0.04)`；左下播放图标 0.17 方块，`semi_white(0.6)` |
| 活动按钮 | `(0, top, 0.38, 0.23)` | `semi_black(0.4)` 底；文字 `size 0.7` 于 `(x+0.026, y+0.026)`；左下图标 0.14 方块 `semi_white(0.4)` |
| 资源包按钮 | `(0.40, top, 0.29, 0.23)` | 同上 |
| 消息图标 | `(0.71, top, 0.11, 0.11)` | `semi_black(0.4)` 底，图标内缩 0.01；有新消息时右上角红点半径 0.01 |
| 设置图标 | `(0.71, top + 0.12, 0.11, 0.11)` | 同上，图标外扩 0.004 |
| 用户头像 | 圆心 `(0.92, -top + 0.08)`，半径 0.05 | 圆形头像 + 阴影 + 白描边 |
| 用户名 | 右对齐于 `x = 0.85`，基线为头像中心 | `size 0.6` |
| RKS | 同上，位于用户名下方 | `size 0.4`，`semi_white(0.6)` |

说明：`top` 在首页代码里指「开始按钮底边 + 0.02 + 0.03」，即第二行按钮的顶边；第二行按钮与开始按钮共用一个 3D 倾斜组（倾斜范围 `(0, top - 0.4, 0.83, 0.23)`）。

**插画轮播**：开始按钮里的插画每 4s 换一张，切换用 1.2s 的纵向擦除（上下两张图各占一部分高度，ease-out cubic）。

**角色面板**（点击立绘展开，`cp: 0 → 1`）

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 面板卡片 | `(0.16, (-height - height·cp)/4, 0.6, height)`，`height = 0.8 - clamp((aspect - 16/9)·0.2, max 0.2)` | 3D 倾斜 0.12；`semi_black(0.3)` 底；左侧白色竖条宽 0.01 |
| 角色名 | 卡片顶部 `(x + 0.01, center.y)`，`size 1.4` 粗体 | 随 `cp` 从左侧滑入 0.12 |
| 英文名 | 右下角，自适应字号（从 2.0 起按 0.95 缩到宽度 < 0.7·w） | `semi_white(0.2)` |
| Artist / Designer | 标题右侧，`size 0.34`，`semi_white(0.7)` | 两行 |
| 简介 | 卡片内滚动区，`size 0.4` 多行 | 内边距 0.03 |
| 「更换角色」按钮 | 卡片左上外侧 | 文字按钮 `size 0.3` |

#### 3.3 LibraryPage（曲库）

`phira/src/page/library.rs`。结构 = 左侧 Tabs（§2.9）+ 右侧 `ChartsView`（§3.4）+ 右侧竖排工具按钮。

**工具按钮列**（`library.rs:1437-1572`）

工具按钮是边长 `r.h` 的正方形，`r.h = content_rect.h`，第一个按钮右对齐于内容区右边缘、顶边 `y = -top + 0.04`，后续按钮依次左移 `r.w + 0.02`。按钮底色 `semi_black(0.4)`，图标内缩 0.01。

| 顺序（自右向左） | 按钮 | 说明 |
|---|---|---|
| 1 | 搜索框 | 宽 0.53（空内容时只显示一个方形搜索图标）；有内容时左侧多一个「清除」图标；文字 `size 0.6` |
| 2 | 排序 | 弹出「排序方式」菜单（默认 / 名称 / 难度，线上列表还有 评分） |
| 3 | 收藏（仅本地列表） | 选中态白底 + 金色星标 `rgb(255,193,7)` |
| 4 | 筛选（线上列表） | 弹出筛选菜单 |
| 5 | 导入（仅本地列表） | 加号图标，弹出导入菜单 |
| — | 多选模式 | 顺序变为：操作菜单 / 已选数量（白底黑字 `size 0.5`）/ 取消 |

**分页**（线上列表）：内容区底部留 0.08；页面文字「x / y」居中于 `y = r.bottom() + 0.034`，`size 0.5`；「上一页 / 下一页」文字按钮位于左右各 0.3。

**下拉刷新**：线上列表顶部下拉时显示「松开刷新」提示。

#### 3.4 ChartsView（歌曲卡片网格）

`phira/src/charts_view.rs`。phi 系最核心的列表形态。

**网格**：每行 4 张卡片，行高 0.3，卡片内边距 0.013。即卡片矩形 `(pad, pad, cw - 2·pad, 0.3 - 2·pad)`，`cw = 内容宽 / 4 ≈ 0.4175`，卡片实际约 `0.39 × 0.27`。内容超出时纵向滚动（`Scroll`）。

**卡片内容**（自下而上绘制）

| 层 | 内容 |
|---|---|
| 1 | 按钮形状 + 阴影（`DRectButton` 默认 `radius 0.005`） |
| 2 | `semi_black(按钮透明度)` 底 |
| 3 | 谱面插画，裁剪居中，矩形外扩 0.01 以盖住圆角 |
| 4 | 纵向渐变：顶部 `semi_black(0.4)` → 底部 `semi_black(0.8)` |
| 5 | 右上难度标签：文字 `size 0.52 · (r.w / cw)`，右对齐于 `(r.right() - 0.016, r.y + 0.016)`，最大宽 `r.w · 2/3`；文字外扩 0.008 的圆角底（`radius 0.01`，背景色 α0.7）。等级文本不含「Lv.」时自动补 `Lv.{难度}` |
| 6 | 左下曲名：`size 0.6 · (r.w / cw)`，左对齐于 `(r.x + 0.01, r.bottom() - 0.02)`，最大宽 = 卡片宽 |
| 7 | 左上符号（多选序号 / 特殊标记）：`size 0.8 · (r.w / cw)` |
| 8 | 多选选中态：`rgb(30,136,229)` 描边（外扩 0.008，圆角 0.003）+ 同色 α0.4 填充 + 中心序号（粗体 `size 1.2 · (r.w/cw)`） |

**交互与转场**

- 单击卡片 → 进入 SongScene，同时卡片矩形补间到全屏（0.4s，`p = (1-p)^4` 即 ease-out quart；圆角 `0.02·(1-p)`；覆盖 `semi_black(0.55)`）。
- 返回时从全屏缩回卡片，并 0.2s 淡入。
- 长按 0.5s → 弹出卡片操作菜单（`Rect(cw·2/3, ch·2/3, 0.35, 0.4)`）。
- 加载中：内容区中心转圈 + 文字。

#### 3.5 SongScene（谱面详情 / 准备界面）

`phira/src/scene/song.rs`。背景 = 模糊插画铺满 + `semi_black(0.55)`。

**布局**

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 返回键 | `back_rect` | 图标 |
| 曲名 | `(back.right() + 0.02, back.y)`，最大宽 `0.57 - back.right()` | `size 1.2` |
| 曲师 | `(back.x + 0.02, back.bottom() + 0.03)` | `size 0.5`，`semi_white(0.8)` |
| 评级图标 | `(-0.94, top - 0.31, 0.25, 0.25)` | 按历史成绩取 `icon_index(score, fc)`（见 §4.9） |
| 分数 | 评级图标右侧，基线为图标中心，7 位补零 | `size 1.2`，PGR 数字体 |
| 准确率 | 分数下方 `+0.01` | `"{:.2}%"`，`size 0.7`，`semi_white(0.7)` |
| 排行榜入口 | 分数上方 0.09 方块图标 + `#名次` | 名次文字 `size 0.7`；加载中显示小转圈 |
| 开始按钮 | `(1 - 0.08 - 0.26, top - 0.08 - 0.26, 0.26, 0.26)` | `semi_white(0.3)` 底 + 阴影；图标内缩 0.04；本地谱面为「播放」图标，未下载为「下载」图标 |
| 工具条 | 右上角，自右向左：菜单 / 信息 / 收藏 / 编辑 / Mod | 每个图标 0.08，间距 0.03，首个图标右边缘 `x = 1 - 0.03`，顶边 `y = -top + 0.03`；不可用时着色 `semi_white(0.4)` |

**侧栏面板**（点击工具条图标从右侧滑出）

| 项 | 值 |
|---|---|
| 遮罩 | `semi_black(p × 0.6)` |
| 面板宽度 | 信息 0.75 / Mod 0.8 / 排行 0.94 / 编辑 0.9 |
| 滑入 | 面板左边缘从 `1.04` 补间到 `1 - w`，0.32s，ease-out cubic |
| 面板底 | 水平渐变：左透明 → 右 `semi_black(0.7·p)`，左侧留 0.2 的渐变过渡 |
| 内容 | `Scroll`，内边距 0.03 |

- **信息面板**：条目 = 标题（`size 0.4`，`semi_white(0.7)`）+ 内容（`size 0.6` 多行）。字段：名称 / 曲师 / 谱师 / 难度（`"{level} ({difficulty:.1})"`）/ 简介 / 评分（`"{:.2} / 5.00"`）/ 类型 / 标签 / ID；上传者与协作者为头像 + 名称行。
- **Mod 面板**：标题粗体 `size 0.9`；每项行高 0.15：标题 `size 0.6`、副标题 `size 0.35`（`semi_white(0.6)`），右侧开关按钮 `0.2 × 0.09`（开：白底 + 深字「ON」；关：背景色底 + 白字「OFF」）。Mod 列表：自动游玩、镜像（Flip X）、淡入、淡出、Nightcore、彩虹、AP 即死、FC 即死、禁用着色器。
- **排行面板**：每行高 0.14：名次 `#n`（PGR 字体 `size 0.52`）、头像（半径 0.05）、名称（`size 0.5`）、分数（右对齐 `size 0.6`）、RKS（`size 0.4`，`semi_white(0.6)`）。

**进入游戏**：点击开始 → 后台准备谱面并加载 `LoadingScene`（或解锁视频 `UnlockScene`）→ 模糊背景就绪后播放「幕布」动画：延迟 0.2s，0.4s ease-out cubic，一块「模糊背景 + `semi_black(0.3)`」的全屏矩形从屏幕底边向上盖满（`r.y += r.h·(1-p)`），带阴影（`radius 0.01`、`base 0.5`）。

**其他**：「更多」菜单（弹出菜单，最多 5 行）、评分对话框、标签对话框、编辑/上传时的全屏加载。

#### 3.6 SettingsPage（设置）

`phira/src/page/settings.rs`。结构 = 左侧 Tabs（常规 / 音频 / 谱面 / 调试 / 关于）+ 右侧滚动列表。

**列表项**

| 项 | 值 |
|---|---|
| 行高 | 0.15 |
| 标题 | `size 0.6`，左内边距 0.06，垂直居中（`no_baseline`） |
| 副标题 | `size 0.35`，`semi_white(0.6)`，最大宽 1.4，位于标题下方（间隔 0.01），整体垂直居中 |
| 右侧控件区 | `Rect(w - 0.3, (0.15 - 0.1)/2, 0.26, 0.1)`（宽 0.26、高 0.1） |
| 开关 | 文字按钮「ON / OFF」`size 0.5`：开 = 白底深字，关 = `semi_black(0.4)` 底白字 |
| 选择项 | 文字按钮，点击弹出菜单 |
| 数值 | 细滑块（§2.10） |
| 动作 | 文字按钮（如「清理缓存」「导出日志」） |

**保存**：任何修改后 0.5s 自动保存。**关于页**：图标居中 + 粗体标题 `size 0.6` + 正文 `size 0.55` 居中多行。

#### 3.7 RespackPage（资源包）

`phira/src/page/respack.rs`。

| 元素 | 矩形 | 外观 |
|---|---|---|
| 左侧列表 | `(-0.92, cr.y, 0.47, cr.h)` | 圆角 0.005，`semi_black(0.4)`；条目行高 0.1、间距 0.02，文字 `size 0.7`，选中项白底深字；末尾「+」导入按钮 `size 0.8` |
| 右侧预览 | `content_rect` 右移 0.29、收窄 | 圆角 0.005，`semi_black(0.4)` |
| 预览内容 | 左列：三种音符 + 多押变体（每组宽 0.16，行距 `(cr.h - 0.4)/2`） | `ScaleType::Fit` |
| 长条演示 | `Rect(0.1, cr.y + 0.1, 0.16, cr.h - 0.38)` | 长条的 头 / 身 / 尾 贴图切分预览（普通 + 多押各一条） |
| 打击演示 | 判定线 `Rect(cx - 0.2, 0.12 - 0.004, 0.4, 0.008)` 白色；音符每 1.5s 下落 0.9s，命中时播放对应打击音效与特效 | |

#### 3.8 ProfileScene（个人资料）

`phira/src/scene/profile.rs`。背景 = 插画铺满。

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 返回键 | `back_rect` | |
| 左侧资料卡 | `(-0.85, -top + 0.1, 0.6, 2.0)` | 圆角 0.02，阴影 `elevation 0.01`，底色 `Ui::background()`；内部可滚动 |
| 头像 | 卡片水平居中，`y = 卡顶 + 0.12 + 0.05`，半径 0.12 | 圆形头像 |
| 用户名 | 头像下 0.03，居中 | `size 0.74` |
| `#ID` | 用户名下 0.01 | `size 0.35`，`semi_white(0.5)` |
| RKS | 下 0.01 | `size 0.5` |
| 简介 | 下 0.01 | `size 0.4` 多行，最大宽 = 卡宽 - 0.04 |
| 徽章 | 下 0.01 | `size 0.5` |
| 上次登录 | 下 0.01 | `size 0.4`，`semi_white(0.6)` |
| 操作按钮 | 宽 0.4、高 0.1，间距 0.02 | 文字按钮 `size 0.6`（打开网页 / 网页登录 / 退出 / 删除（红色）） |
| 右侧成绩网格 | `(卡右 + 0.05, 卡顶, 0.9 - 卡右, 1.5)`，两列 | 行高 0.2，内边距 0.02；每格 = 插画 + `semi_black(0.6)` + 左侧评级图标（边长 = 行高 - 0.04）+ 曲名 `size 0.56` + 分数 `size 0.6`（`semi_white(0.6)`，FC 时追加 `[FC]`） |

#### 3.9 ChapterScene（章节选择）

`phira/src/scene/chapter.rs`。背景 = 章节封面 + `semi_black(0.3)`。

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 返回键 | `back_rect` | |
| 章节标题 | `(-0.83, -0.35, 0.6, 0.12)`，矩形裁剪 | 粗体 `size 1.4`，0.4s ease-out cubic 自下而上滑入 0.1 |
| 章节简介 | 标题下 0.02 | `size 0.44` 多行，最大宽 0.74 |
| 难度按钮 | `(-0.83, 0.3, 0.24, 0.1)` | 文字按钮 `size 0.6` 粗体；颜色 Easy `#16A34A`、Hard `#F97316`、Extreme `#DC2626`；点击循环切换 |
| 右侧歌曲列 | `(0.2, -top, 0.6, 2·top)` 滚动区 | 卡片 `0.5 × 0.3`，间距 0.05，纵向吸附滚动；卡片 = 插画 + `semi_black(0.4)` + 右上难度标签 `size 0.52` + 左下曲名 `size 0.6` |

#### 3.10 UnlockScene（解锁视频）

`phira/src/scene/unlock.rs`。全屏播放解锁视频（等比缩放居中），播完黑场 1s，右下角转圈，然后淡入到模糊背景 + `semi_black(0.3)`，随后进入加载/游戏场景。没有视频源时直接跳过。

#### 3.11 LoadingScene（加载卡片）

`prpr/src/scene/loading.rs`。phi 系最出名的「加载卡片」。

**时间线**

| 阶段 | 时长 | 说明 |
|---|---|---|
| 淡入 | 0.6s | 整体透明度线性 0 → 1 |
| 最短停留 | 1.0s（`BEFORE_TIME`） | 资源就绪后也要等满 |
| 滑出 | 1.4s | 整卡向左滑出 `dx = -(p^3)·2`（ease-in cubic，位移 2 单位） |
| 等待 | 0.4s | 之后才切到 GameScene |

**卡片布局**

| 元素 | 矩形 / 位置 | 外观 |
|---|---|---|
| 卡片 | `Rect(-0.65, -0.7·top, 1.3, 1.4·top)` | 圆角 0.008 + 阴影；底色 = 插画主题色 α0.6 |
| 插画区 | 卡片去掉底部 0.16 高的信息条 | 插画裁剪居中；底部纵向渐变 `semi_black(0.5)` → 透明 |
| 曲名 | `(卡左 + 0.04, 信息条中心)`，锚点 (0,1) | `size 0.7` |
| 曲师 | `(卡左 + 0.04, 信息条中心 + 0.012)`，锚点 (0,0) | `size 0.4`，副色 |
| 「Chart」「Cover」标签 | `x = 卡左 + 1.3·0.65 + 0.03`，上下各偏移 `0.16/6` | 粗体 `size 0.45`，副色 |
| 谱师 / 画师 | 标签右侧 + 0.12 | `size 0.45`，主色 |
| 转圈 | `(1 - 0.07, top - 0.07)`，半径 0.04、线宽 0.01 | 滑出阶段透明度按 `(1-p)^3` 淡出 |
| 提示语 | `(-0.95, top - 0.05)`，锚点 (0,1) | `size 0.47`，白色 |

主色/副色由 `Ui::main_sub_colors(use_black, alpha)` 决定：主题色偏亮时用深色文字。

---
### 4. 玩法画面与结算

#### 4.1 舞台

| 项 | 规则 | 来源 |
|---|---|---|
| 宽高比 | `aspect = min(谱面宽高比(默认 16/9), 窗口宽高比)`；`force_aspect_ratio` 为真时固定为谱面值 | `prpr/src/core/resource.rs:597-619` |
| 舞台矩形 | 以 `aspect` 居中于窗口（letterbox），舞台内 `top = 1 / aspect` | 同上 |
| 背景 | 谱面背景图「裁剪居中」铺满舞台 | `prpr/src/scene/game.rs:1173-1187` |
| 背景压暗 | 黑色覆盖舞台，透明度 = `入场透明度 × info.background_dim`（默认 0.6） | 同上 |
| 相机 | `zoom = (1, -aspect)`，即 y 向下；判定线 y 单位是「半屏高」，绘制时除以 `aspect` 换成半屏宽单位 | `prpr/src/core/object.rs:53-57` |

#### 4.2 渲染管线（顺序即层级）

`prpr/src/scene/game.rs:1142-1255`

1. 背景 → 谱面渲染目标（MSAA 输入缓冲）。
2. 黑色压暗层（舞台矩形）。
3. **谱面本体**：按 `order`（z_index 排序后的线序）逐线绘制；每条线先画线，再画它的音符（线上方音符在前，翻转后的下方音符在后）；所有音符按 `(类型顺序, 贴图)` 批量提交后统一绘制。
4. MSAA 解析到输出缓冲；在输出缓冲上绘制：
   - 漏判音符（红色淡出）；
   - 打击特效与粒子；
   - HUD；
   - 暂停面板 / 倒计时。
5. 屏幕空间特效（见 §4.6）。
6. 把缓冲整张贴到窗口。

要点：**HUD 与特效画在解析后的缓冲上**，不参与 MSAA，也不受谱面特效影响。

#### 4.3 判定线

`prpr/src/core/line.rs:236-364`

| 项 | 值 |
|---|---|
| 形状 | 以线原点为中心、沿局部 x 轴的矩形 |
| 半长 | `info.line_length × settings.line_length_scale`（默认 6 × 1.0，即远超屏幕，等效全宽） |
| 粗细 | 0.0100 单位；`line_reference_y_axis` 为真时 `0.0150 / aspect` |
| 颜色 | 线自身颜色动画；未指定时用 `res.judge_line_color`：**无 good/bad/miss 时 = 资源包 perfect 色；只有 good 时 = good 色；否则白色** |
| 透明度 | `线 alpha × 入场透明度` |
| 变换 | 旋转（度，y 向下坐标系里正值顺时针）→ 平移 `(x, y/aspect)`；有父线时叠加父线变换 |
| 其他类型 | 贴图线（按原图像素尺寸绘制）、GIF 线、文字线（`size 1.0` 居中）、画笔线（把圆画到离屏纹理再整屏贴上） |
| 层级 | `Chart.order`（按 z_index 排序） |

**挂载 UI（attach_ui）**：谱面可以把 HUD 元素挂到某条判定线上（`UIElement`: 分数 / 连击数字 / 连击标签 / 暂停键 / 曲名 / 难度 / 进度条）。挂载后该元素用线当前的平移、旋转、缩放、颜色与透明度绘制（`prpr/src/core/chart.rs:88-112`）。RasterBeat 没有这个机制时，HUD 固定在屏幕上即可，接口里预留挂载开关。

#### 4.4 音符

`prpr/src/core/note.rs`

**尺寸**

| 项 | 值 |
|---|---|
| 半宽 | `config.note_scale × 0.13175016` 单位（默认 1.0 × 0.13175，即音符宽 = 屏宽的 13.175%） |
| 半高 | `贴图高 / 贴图宽 × 半宽`（跟随贴图宽高比） |
| 多押高亮 | 开启 `double_hint` 且音符是「多押」时改用 `_mh` 贴图，并按 `mh宽 / 普通宽` 放大 |

**位置**（在线的局部坐标系里）

```
spd         = 音符速度 × ctrl.y
height      = 音符 floorPosition / aspect × spd
line_height = 判定线当前 floorPosition / aspect × spd
base        = height - line_height            ← 音符相对线的纵向偏移（单位）
局部平移    = (音符x × incline补偿 × ctrl.pos, base)
```

- 线上方音符（`above = true`）直接绘制；线下方音符（`above = false`）整体绕原点翻转（y 取反）且旋转 +180°。
- `incline`（倾斜）会按纵向位置压缩 x：补偿系数 = `1 - sin(incline) × (base×aspect + 音符y) × 900/2/360`。

**绘制顺序**：同一线内按类型分批，顺序为 **长条(0) → 拖(1) → 点击(2) → 划(3)**（`NoteKind::order`）。所有线的音符最终按这个顺序统一提交，所以长条永远在最底层。

**长条**

| 部件 | 位置 | 贴图来源 |
|---|---|---|
| 身体 | 从 `bottom = height - line_height`（按住后为 `line_height` 基准）到 `top = end_height - line_height` | `hold_body_rect()`；`hold_repeat` 时用单独的身体贴图并按长度重复 |
| 头 | 身体下端之下：`bottom - 头高×2`（`hold_compact` 时 `bottom - 头高`）；开始按住后默认不再画（`hold_keep_head` 时保留） | `hold_head_rect()` |
| 尾 | 身体上端：`top`（`hold_compact` 时 `top - 尾高`） | `hold_tail_rect()` |

**可见性与淡出**

- 已判定（非长条）→ 不绘制；长条在结束后消失。
- 超过线后 0.16s 内线性淡出（`FADEOUT_TIME = 0.16`）；`fake` 音符到点后直接消失。
- 线下音符只有该线开启 `show_below` 才画。
- 漏判（Bad）音符：以 `rgb(0.4235, 0.2627, 0.2627)` 染色，0.5s 内淡出（`BAD_TIME = 0.5`）。
- Mod「淡入 / 淡出」：按 `LIMIT_BAD = 0.22` 的时间窗线性改变透明度。

#### 4.5 打击特效与粒子

`prpr/src/core/resource.rs:302-372`

每次判定成功（Perfect / Good）在**音符当前世界位置**发射：

| 发射器 | 数量 | 参数 |
|---|---|---|
| 特效（`hit_fx.png` 图集） | 1 | 尺寸 = `hit_fx_scale × note_scale / 5` 单位；寿命 = `hit_fx_duration`（默认 0.5s）；逐帧播放图集；初始速度 0；旋转 = 音符旋转（仅 `hit_fx_rotate` 开启时），否则 0；颜色 = 资源包 perfect/good 特效色（可用音符自定义色覆盖） |
| 方块粒子 | 4 | 尺寸 = `hit_fx_scale × note_scale / 44`；初速度 `2.5 × scale`，随机 ±10%；线性加速度 -6；方向全向；尺寸随机 ±30%；颜色曲线 白 → α0.7 → 透明；`hide_particles` 时不发射 |

长条按住期间每 0.15s 发射一次（同上，颜色随当前判定为 perfect/good）。`config.particle` 关闭时完全不发射。

#### 4.6 屏幕特效

谱面可挂载 10 种后处理着色器（`prpr/src/core/effect.rs:10-22`，实现在 `prpr/src/core/shaders/*.glsl`）：`chromatic`、`circle_blur`、`fisheye`、`glitch`、`grayscale`、`noise`、`pixel`、`radial_blur`、`shockwave`、`vignette`。每个特效可指定作用时间窗、缓动与若干 `float / vec2 / vec3 / vec4` 参数。

「禁用着色器」Mod 或 `disable_effect` 开启时跳过全部特效。

#### 4.7 HUD

`prpr/src/scene/game.rs:370-552`。`eps = 0.02 / aspect`，`top = -1 / aspect`（舞台顶部），`margin = 0.03`。

入场进度 `p`（Starting 阶段 `1-(1-t/0.7)^3`，Playing = 1，Ending = `1 - min(t/(0.7+0.3), 1)^2`）让 HUD 从屏幕外滑入：纵向偏移 `-(1-p)×0.4`（顶部元素）或 `+(1-p)×0.4`（底部元素）。

| 元素 | 位置 | 字号 / 颜色 |
|---|---|---|
| 分数 | 右上：锚点 (1,0)，`(1 - margin, top + eps×2.2 - (1-p)×0.4)` | 7 位补零，`size 0.8`，PGR 数字体，白色 |
| 实时准确率（可选） | 分数下方 0.07 | `"{:05.2}%"`，`size 0.4`，PGR 数字体，透明度 ×0.7 |
| 暂停键 | 中心 `(0.015×4 - 1, top + eps×3.5 - (1-p)×0.4 + h/2)`；两条竖条，各宽 0.015、高 0.048，间距 0.03 | 命中半径 0.05；开启「双击暂停」时第一次点击只显示白色半透明圆（半径 0.05，α0.5），0.7s 内第二次点击才暂停 |
| 连击数（≥3 时显示） | 顶部居中：`(0, top + eps×2 - (1-p)×0.4)`，锚点 (0.5, 0.5) | `size 1.0`，PGR 数字体 |
| 连击标签 | 连击数下方 0.01 | 「COMBO」（自动游玩时为「AUTOPLAY」），`size 0.4`，PGR 数字体 |
| 曲名 | 左下：锚点 (0,1)，`(-1 + margin, -top - eps×2.8 + (1-p)×0.4)` | `size 0.5`，最大宽 0.8 |
| 难度 | 右下：锚点 (1,1)，`(1 - margin, 同上)` | `size 0.5` |
| 进度条 | 顶部全宽：已播放部分 `Rect(-1, top, 2×进度, eps×1.0)` | `semi_white(0.6)`；白色游标宽 0.006 |

所有 HUD 元素都支持被谱面挂载到判定线（见 §4.3）。

#### 4.8 暂停与继续

`prpr/src/scene/game.rs:554-790`

- **暂停面板**：全屏 `rgba(0,0,0,0.6)` + 三个图标（边长 0.12）：
  - 返回：中心 `x = -0.17`；重试：中心 `x = 0`；继续：中心 `x = +0.17`（`s = 0.06`，图标间距 `2s + w = 0.17`）。
  - 命中区为以各中心为圆心、半边长 0.06 的正方形。
- **继续 = 回退 3 秒**：音乐与谱面时间回退 3s，然后用 3 秒倒计时过渡：黑色覆盖层透明度 `1 - dt/3`，屏幕中央显示 `3 / 2 / 1`（`size 1.0`，PGR 数字体），倒计时结束后开始演奏。
- **重试**：整局重置（判定、谱面、粒子、缓存）。「无重试」模式下重试按钮禁用。

#### 4.9 判定与计分（参考实现）

RasterBeat 已有自己的判定系统，这里只记录 Phira 的参数，便于对齐手感（`prpr/src/judge.rs`）。

| 常量 | 值 | 含义 |
|---|---|---|
| `LIMIT_PERFECT` | 0.08 s | Perfect 窗口（除以播放速度） |
| `LIMIT_GOOD` | 0.16 s | Good 窗口 |
| `LIMIT_BAD` | 0.22 s | Bad 窗口（仅点击音符） |
| `UP_TOLERANCE` | 0.05 s | 提前抬手容差 |
| `FLICK_SPEED_THRESHOLD` | 0.8 | 划键所需滑动速度 |
| `DIST_FACTOR` | 0.2 | 命中判定区域的横向外扩系数 |

| 公式 | 内容 |
|---|---|
| 准确率 | `(perfect + 0.65 × good) / 音符总数` |
| 分数 | 全 Perfect → `1000000`；否则 `round((0.9 × 准确率 + 0.1 × 最大连击/音符总数) × 1000000)` |
| 评级图标索引 | `<700000 → F`，`<820000 → C`，`<880000 → B`，`<920000 → A`，`<960000 → S`，`≥960000` 且非 FC → `V`，`≥960000` 且 FC → `FC`，`=1000000` → `φ` |

评级图标资源顺序为 `[F, C, B, A, S, V, FC, φ]`（`prpr/src/core/resource.rs`，`assets/rank/*.png`）。

#### 4.10 流程状态机

`prpr/src/scene/game.rs:867-1010`

| 状态 | 行为 |
|---|---|
| `Starting` | 0.7s（`BEFORE_TIME`）：整体透明度 `1-(1-t/0.7)^3`，HUD 滑入；结束后时间轴归零并跳到 `min(offset, 0)` |
| `BeforeMusic` | 等待时间 ≥ 0 时开始播放音乐 |
| `Playing` | 正常演奏；时间 > `曲长 + 0.5s`（`WAIT_TIME`）进入 Ending |
| `Ending` | 0.7s 淡出（`AFTER_TIME`）+ 0.3s，然后叠加 `EndingScene` |

结束时按模式生成结果：正常模式保存成绩并叠加结算；练习 / 无重试 / 观战模式直接弹出；调整偏移模式把偏移值回传。

#### 4.11 EndingScene（结算）

`prpr/src/scene/ending.rs`。场景时间从 `-0.4s` 起算（留 0.4s 黑场衔接）。

**开场：扇形擦除**

以屏幕外左下方 `ct = (-0.55, 1.2)` 为圆心，扫过一个 1.8 rad 的扇形，把插画「擦」出来：

```
p           = easeOutCubic(clamp((t - 0.1) / 1.7))
sector_start = p × (angle_end - angle_start - 1.8) + angle_start
```
其中 `angle_start = atan2(1.25 - (-0.55), 0.9 - 1.2) × 0.4`，`angle_end = atan2(-0.15 + 0.55, -0.7 - 1.2)`。第二层扇形（更窄，0.9 rad）用外扩 0.15 的插画叠加，产生「双层擦入」的层次感。当扇形前沿越过屏幕顶部（`project_y < top`）后才开始绘制信息区。

**信息区布局**（`ending.rs:274-624`，整体沿斜率 `0.4 / 1.9` 倾斜，行内 x 偏移 `(1.2 - y) / 1.9 × 0.4`）

| 元素 | 位置 | 外观 |
|---|---|---|
| 底部信息栏 | `Rect(-1, -top + 0.12, 2, 0.34)` | 水平渐变：背景色（左）→ 背景色 α0.1（右） |
| 曲名条 | `Rect(-1, -top + 0.05, 2, 0.07)` | 背景色 α0.3 |
| 曲名 | `(-0.53 + 斜率偏移, 条顶 + 0.012)` | `size 0.56`，`semi_white(0.6)`，最大宽 0.8 |
| 难度 | `(0.97, 同上)`，锚点 (1,0) | `size 0.56`，`semi_white(0.7)` |
| 「详情」开关 | `(1 - 0.02, 信息栏底 + 0.02)`，锚点 (1,0) | 粗体 `size 0.5`；开启后变 `semi_white(0.4)` |
| 评级图标 | 中心 `(0.75, 信息栏中心)`，半径 0.13（入场时由 0.18 收到 0.13） | 透明度 `clamp((t-1.7)/0.7)^2` |
| 分数 | `y = -top + 0.21`，左起 `lf = -0.48 + 斜率偏移` | 7 位数字逐位滚动：`size 1.5`，PGR 数字体；每位进度 `p_i = easeOutCubic(min(1, P × (1 + (0.16×(6-i))^2)))`，`P = clamp((t-0.9)/1.7)`；数字从 `+7` 滚到目标；矩形裁剪 |
| 「新纪录 +差值」 | 分数右上方，锚点 (1,1) | 粗体 `size 0.5`，`semi_white(pf)`，`pf = clamp((t-2.0)/0.4)` |
| 统计行 | 分数下方 0.03 | 「ACCURACY 98.76% \| ERROR ±12ms \| AVG FPS 120.0」，标签 `semi_white(0.6)`、数值 `semi_white(0.8)`、分隔符 `semi_white(0.4)`，全部粗体 `size 0.5` |
| 判定统计 | `y = -top + 0.4 + top×0.3`，左起 `x = -0.26 + 斜率偏移` | 四行「PERFECT / GOOD / BAD / MISS」：标签右对齐粗体 `size 0.64`（`semi_white(0.6)`），数值在 `x + 0.06`；「详情」模式下前三个改为 `-早判数`（`#81D4FA`）+ `+晚判数`（`#FFAB91`） |
| 最大连击 | 标签在 `lf + 0.42` 右对齐；条 `Rect(标签右 + 0.03, y + 0.004, 0.45, 行高)` | 平行四边形（斜率 4.75）：底 `semi_black(0.4)` 全长，白色填充比例 = 连击/总数；文字「{combo} / {总数}」粗体 `size 0.4` 居中，白色部分上再叠黑色文字（裁剪） |
| RKS 变化 | 最大连击下一行 | 标签 + 数值（`{:+.2}` 或 `-`） |
| 状态与 Mod 徽标 | 信息栏底边 `ty`，左起 `base_x = -0.55 + 斜率偏移` | 「UNRATED / 倍速」文字：粗体 `size 0.5`、`semi_black(0.6)`，底下垫一条从屏幕左缘延伸过来的白色平行四边形；Mod 图标：0.04 高、0.06 宽的白色平行四边形，图标 `0.036` 着色 `semi_black(0.6)`，间距 0.02 |
| 玩家徽章 | `Rect(-0.96, -top + 0.04, 宽, 0.1)`，宽 = `0.1 + 0.02 + min(名字宽, 0.4) + 0.02` | 圆角胶囊 `semi_black(0.6)`；头像半径 0.05；名字 `size 0.6`；RKS `size 0.4`（`semi_white(0.7)`）；整体透明度 `pf` |
| 按钮 | 「继续」`Rect(0.71, top - 0.14, 0.25, 0.1)`；「重试」在其左侧，间距 0.02 | 继续 `#3F51B5`、重试 `#78909C`；左侧图标半径 0.03；文字居中于图标与右边缘之间，粗体 `size 0.44` |

**退出**：点击按钮后 0.5s ease-out cubic，一张「背景 + 半透明黑」的矩形从下方滑上盖满（重试用背景 α0.3，继续用插画 α0.55），随后 `Pop`（重试）或 `PopN(2)` 并把最好成绩回传给谱面详情页。

**音频**：进入 0.4s 后播放结算 BGM（`ending.ogg`），离开时暂停。

---
### 5. 与 RasterBeat harness 的对接

#### 5.1 现有模块（不要改）

| 模块 | 位置 | 说明 |
|---|---|---|
| 渲染器 | `src/render/Renderer.hpp` | 逻辑像素、左上原点；支持平移 + 等比缩放变换、透明度栈、轴对齐矩形裁剪、圆角矩形（含两色渐变、描边、阴影、旋转）、圆、环、线、图片（圆角 / 旋转 / 染色 / 适配 / 源矩形）、文本、图标、离屏模糊 `blurTexture` |
| 基础类型 | `src/render/Types.hpp` | `Vec2 / Rect / Color / ShadowStyle / RoundRectStyle / ImageOptions / ImageFit` |
| 文本 | `src/render/Text.hpp` | `TextStyle`（字号 px、字重、对齐、最大宽、换行、行高、字距、阴影）、`TextMetrics` |
| 谱面 | `src/chart/Chart.hpp` | `Chart / JudgeLine / Note / NoteType / NoteSide / LineState / ChartMetadata` |
| 判定 | `src/game/GameSession.hpp` | `GameSession / Judgement / PlayResult / InputEvent / NoteRuntimeState / JudgeRecord` |
| 谱面库 | `src/chart/Library.hpp` | `ChartLibrary / LibraryEntry / ImportResult` |
| 资源包 | `src/respack/ResourcePack.hpp` | `ResourcePack / RenderConfig`（hit_fx 网格与时长、hold 图集、perfect/good 颜色、粒子开关） |
| 音频 | `src/audio/AudioEngine.hpp` | 音乐 / 音效播放 |
| 缓动 | `src/core/Motion.hpp` | `CubicBezier / Tween` |
| 现有 UI | `src/ui/Ui.hpp`、`src/ui/Theme.hpp`、`src/app/App.hpp` | Fluent 桌面风格（侧边栏 + 页面 + 对话框 + Toast），**这一层将被替换** |

#### 5.2 新增模块（`rb::phi`，见 `interfaces/`）

| 文件 | 职责 |
|---|---|
| `PhiUnits.hpp` | `View`（Phira 单位 ↔ 逻辑像素）、`URect`（带 feather / 圆角 / 命中）、文本字号换算、缓动函数、颜色工具 |
| `PhiStyle.hpp` | 全部样式常量：颜色、圆角、阴影、时长、通用布局矩形 |
| `PhiScene.hpp` | `IScene / IPage / SceneHost`、场景栈语义、`Fader / SFader` |
| `PhiWidgets.hpp` | `ICanvas`（在 Phira 单位下绘制，内部转调 `rb::Renderer`）与全部控件 |
| `PhiScreens.hpp` | 各界面类接口 + 每个界面的布局常量 |
| `PhiGameView.hpp` | 玩法画面渲染接口、HUD 状态、舞台度量、音符/判定线/特效绘制契约 |
| `PhiData.hpp` | 谱面信息、成绩、资源包视图、配置、Mod |
| `PhiAssets.hpp` | 图标 / 评级 / 音符贴图 / 字体 / 音效清单与加载接口 |

#### 5.3 关键对接点

1. **坐标**：所有 phi 代码只用 Phira 单位；只有 `ICanvas` 内部做换算（§1.1）。玩法舞台额外套一层 `Stage`（letterbox）。
2. **谱面坐标换算**：`Chart` 里的横坐标是「屏宽归一化（0..1，0.5 为中心）」，换成 Phira 单位：`x_unit = (x - 0.5) × 2`；纵向「半屏高」单位绘制时除以 `aspect`（§4.1）。
3. **文本**：`size s` → `TextStyle.size = 0.04 × s × 舞台宽`（§1.3）；`no_baseline()` 对应 `TextVAlign::Top` + 自行按基线换算，建议 `ICanvas` 统一处理；`max_width` 单行 → `TextStyle.maxWidth` + `wrap=false`；`multiline` → `wrap=true`。
4. **字体**：需要给 `TextStyle` 增加字体槽（至少「默认 / 粗体 / PGR 数字体」三种），PGR 数字体用于分数、连击、结算、倒计时。
5. **资源包**：直接复用 `rb::respack::ResourcePack` / `RenderConfig`；`PhiAssets` 只补 UI 图标、评级图标、Mod 图标、字体与 UI 音效。
6. **判定**：保留 `GameSession`，只在 `PhiGameView` 里消费 `PlayResult` 与逐音符判定事件来触发特效、漏判音符、连击与分数。
7. **音频**：进入叠加场景时暂停 BGM 并加低通（Phira 用 `lowpass = 0.95`），结算播放 `ending` 音轨。

#### 5.4 渲染器需要补的能力（按优先级）

| 能力 | 用途 | 缺失时的降级方案 |
|---|---|---|
| 任意凸多边形填充 `fillConvexPolygon` | 平行四边形（结算、Mod 徽标、连击条）、扇形擦除的三角形带 | 用多次矩形裁剪拼近似 |
| 2D 仿射变换（含斜切、非等比缩放） | 结算整体倾斜、扇形、3D 按钮的 2D 近似 | 用旋转 + 缩放近似 |
| 离屏渲染目标（可带 MSAA） | 3D 倾斜按钮、谱面缓冲、整屏特效 | 3D 倾斜退化为「按下缩放 + 阴影」 |
| 多边形 / 扇形裁剪 | 结算开场的扇形擦除、圆角图片裁剪 | 预渲染遮罩贴图 |
| 字体槽（自定义字体文件） | PGR 数字体 | 用等宽数字字体近似 |
| 粒子批量绘制 | 打击特效方块粒子 | 逐个 `drawImage`，数量 ≤ 200 时可接受 |

#### 5.5 分阶段实施

| 阶段 | 内容 | 完成标准 |
|---|---|---|
| **P0 基础层** | `PhiUnits / PhiStyle / PhiScene / PhiWidgets`（画布、文本、按钮、滚动、阴影、弹窗、消息、标签页、加载、Fader） | 能画出一个带背景、标题、返回键、三个立体按钮的静态界面，坐标与本文 §3.2 一致 |
| **P1 主流程界面** | MainScene + HomePage + LibraryPage（ChartsView）+ SongScene + LoadingScene | 能从主菜单点进曲库、点开谱面详情、看到加载卡片再进入玩法；卡片放大转场与幕布转场生效 |
| **P2 玩法画面** | `PhiGameView`：舞台、背景压暗、判定线、音符（点击 / 拖 / 划 / 长条）、打击特效、HUD、暂停与倒计时 | 用真实谱面跑通一局，音符位置与判定一致，HUD 数值正确，截图与 §4 对齐 |
| **P3 结算** | EndingScene：扇形擦除、逐位滚动分数、评级图标、判定统计、连击条、按钮 | 结算截图与 §4.11 逐项对齐；返回 / 重试流程正确 |
| **P4 周边界面** | SettingsPage、RespackPage、ProfileScene、ChapterScene、全局叠加层 | 设置项可改并保存；资源包可切换并即时影响音符与特效 |
| **P5 打磨** | 3D 倾斜、屏幕特效、减少动态效果开关、音频细节 | 观感与 Phira 一致，无明显锯齿 / 错位 |

#### 5.6 验收清单（逐条截图自检）

- 所有界面铺满窗口，无侧边栏 / 标题栏残留；文字不溢出、不重叠。
- 卡片、按钮、弹窗都有圆角与柔和阴影；按下时按钮缩小到 0.96。
- 页面切换是「上滑 + 淡入」，场景切换有 0.35s 黑场。
- 歌曲卡片 4 列、圆角、难度标签在右上、曲名在左下、底部有由浅到深的遮罩。
- 谱面详情：左上返回 + 曲名 / 曲师，左下评级图标 + 7 位分数 + 准确率，右下大播放按钮，右上工具条。
- 加载卡片：居中圆角卡片、插画在上、信息条在下、右下转圈、底部提示语。
- 玩法：判定线全宽、线色随判定状态变化、音符宽度约为屏宽 13%、长条头身尾齐全、击中时有特效与粒子、连击 ≥3 才显示。
- 结算：扇形擦入、分数逐位滚动、评级图标、PERFECT/GOOD/BAD/MISS 四行、连击条、继续 / 重试按钮。
- 任意宽高比（16:9、16:10、21:9、4:3）下布局不破版，玩法舞台始终居中。

---

### 6. 附录

#### 6.1 资源清单（只列清单，不含素材）

**UI 图标**（单色 / 白色为主，绘制时用 `ScaleType::Fit` 放进目标矩形）

| 图标 | 用途 |
|---|---|
| back / close | 返回、关闭、清除搜索 |
| play / download | 开始、下载 |
| retry / resume / proceed | 暂停面板、结算按钮 |
| menu / info / edit / mod / settings / msg / search / order / filter / plus / select / delete / export / question / language / user / leaderboard / medal / respack / heart / heart_outline / star / star_outline / cloud_check / cloud_none / multiplayer / abstract | 各界面工具条、菜单、卡片占位 |
| error / warn / ok / info（消息条四色图标） | Billboard |
| mod/*：`autoplay / flip_x / fade_in / fade_out / nightcore / rainbow / no-shader` | Mod 面板与结算徽标 |

**评级图标**（`rank/`）：`F / C / B / A / S / V / FC / φ`，顺序固定为 `[F, C, B, A, S, V, FC, φ]`。

**资源包贴图**（已有 `rb::respack` 支持）：`click / drag / flick / hold`（各含 `_mh` 多押变体）、`hit_fx`（默认 8×7 帧）。

**字体**：默认字体、粗体、PGR 数字体（7 位定宽数字）。

**音效**：`button`（普通按钮）、`button_large`（大按钮）、`switch`（列表切换）、`click / drag / flick`（打击音）、`ending`（结算 BGM）。

#### 6.2 源码索引

| 内容 | 文件 | 行号 |
|---|---|---|
| 坐标、文本、按钮、滑块、复选框、输入框、转圈、头像 | `prpr/src/ui.rs` | 全文 |
| 文本度量与字号 | `prpr/src/ui/text.rs` | 全文 |
| 滚动 | `prpr/src/ui/scroll.rs` | 全文 |
| 对话框 | `prpr/src/ui/dialog.rs` | 217-260 |
| 阴影 | `prpr/src/ui/shadow.rs` | 46-91 |
| 消息条 | `prpr/src/ui/billboard.rs` | 88-162 |
| 场景栈 | `prpr/src/scene.rs` | 全文 |
| 玩法场景（HUD / 暂停 / 状态机） | `prpr/src/scene/game.rs` | 366-600、867-1290 |
| 加载卡片 | `prpr/src/scene/loading.rs` | 181-315 |
| 结算 | `prpr/src/scene/ending.rs` | 246-698 |
| 判定线 | `prpr/src/core/line.rs` | 211-440 |
| 音符 | `prpr/src/core/note.rs` | 全文 |
| 谱面渲染顺序 / 挂载 UI | `prpr/src/core/chart.rs` | 88-212 |
| 资源、舞台、粒子 | `prpr/src/core/resource.rs` | 302-372、519-650 |
| 判定常量与计分 | `prpr/src/judge.rs` | 19-26、215-251 |
| 缓动表（谱面用） | `prpr/src/core/tween.rs` | 1-120 |
| 特效清单 | `prpr/src/core/effect.rs` | 10-22 |
| 根场景 | `phira/src/scene/main.rs` | 759-911 |
| 页面接口 / Fader / SFader | `phira/src/page.rs` | 49-110、238-420 |
| 主菜单 | `phira/src/page/home.rs` | 291-384、738-900 |
| 曲库 | `phira/src/page/library.rs` | 1421-1660 |
| 歌曲卡片网格 | `phira/src/charts_view.rs` | 462-632 |
| 标签页 | `phira/src/tabs.rs` | 全文 |
| 弹出菜单 | `phira/src/popup.rs` | 90-150 |
| 谱面详情 + 侧栏 | `phira/src/scene/song.rs` | 1099-1415、2688-2938 |
| 设置 | `phira/src/page/settings.rs` | 257-280、350-403 |
| 资源包 | `phira/src/page/respack.rs` | 311-510 |
| 个人资料 | `phira/src/scene/profile.rs` | 429-616 |
| 章节 | `phira/src/scene/chapter.rs` | 280-372 |
| 解锁视频 | `phira/src/scene/unlock.rs` | 全文 |
| 3D 倾斜 | `phira/src/threed.rs` | 全文 |

#### 6.3 术语表

| 术语 | 含义 |
|---|---|
| Phira 单位 | 屏幕中心为原点、`x∈[-1,1]` 的归一化坐标，1 单位 = 半屏宽 |
| `top` | 视口高 / 视口宽，屏幕纵向半高（单位） |
| feather | 矩形四边外扩（负数为内缩） |
| semi_black / semi_white | 带透明度的黑 / 白 |
| DRectButton | 带阴影、按下缩放的立体按钮 |
| Fader | 页栈内切换的滑入淡入转场 |
| SFader | 场景切换的黑场 |
| attach_ui | 把 HUD 元素挂到判定线上的谱面机制 |
| letterbox | 玩法舞台按谱面宽高比居中，四周留黑 |
| hold / drag / flick / click | 长条 / 拖 / 划 / 点击音符 |
| mh（multiple hint） | 多押高亮贴图 |
| ctrl object | 谱面里随「音符高度」变化的控制曲线（alpha / size / pos / y） |

