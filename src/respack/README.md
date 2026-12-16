# 社区资源包接入层（src/respack/）

> 交付：2026-12-16 · 独立模块 · 不修改 harness 已有文件
>
> 状态：**编译通过、221 项自检全绿**（34 项解析/几何 + 187 项真实包校验）

## 这是什么

一套独立的 C++20 模块，让 RasterBeat 能直接使用 **Phira / prpr 的社区资源包格式**（respack）。配合 `assets/presets/` 下已经整理好的 5 套预设。

只有两个源文件 + 一个测试，不依赖 SDL、不依赖 OpenGL，只用到仓库里已有的 `third_party/nlohmann/json.hpp`。harness 可以直接整个文件夹合并，不用动别的东西。

## 现状对照

接入前 harness 的情况：

- 谱面解析（PGR / RPE / PEC）、.pez 导入、判定引擎、自动演示都已具备
- 渲染是 OpenGL 3.3 Core，`Renderer::loadTexture()` / `drawImage()` 已有，`Texture` 带 RAII
- **没有资源包概念**：搜不到 `respack`、`hit_fx`、`holdAtlas`，音符由代码画色块
- 项目尚无 CMakeLists，`App.hpp` 声明的不少实现还只有桩，因此**整包构建暂时做不了**，本模块是单独编译验证的

## 文件

| 文件 | 作用 |
| --- | --- |
| `src/respack/ResourcePack.hpp` | 数据结构 + 全部 API，头文件注释即为接口文档 |
| `src/respack/ResourcePack.cpp` | info.yml 容错解析、包扫描、图集几何计算 |
| `tests/respack_tests.cpp` | 自检程序，可直接对真实预设目录跑 |

## 解决了社区格式的哪些坑

1. **`info.yml` 不是 JSON**：手写一个只认顶层 `key: value` 的容错解析器，不引入 yaml 库。
2. **布尔值写法不统一**：`true` / `True` / `1` / `on` / `off` 都接受（星遗物实际就写的 `True`）。
3. **颜色有两种写法**：`0x79FF9F` 十六进制字面量，以及 prprBlog 页面上常见的十进制 `16766080`，还有带引号的 `"#B1FCFF"`。统一归一成 `0x00RRGGBB`。
4. **BOM 与 CRLF**：有包带 UTF-8 BOM，已剥离。
5. **未知字段直接忽略**：社区一直在加字段，新字段绝不能导致旧引擎加载失败。
6. **坏输入降级不崩溃**：解析失败保留默认值并记进 `issues`，绝不抛异常打断游戏。
7. **每包参数独立**：hitFx 网格从 5×4 到 20×3，holdAtlas 从 30×150 到 140×225，全部按包读取，**不允许写全局常量**。
8. **两种目录布局都能扫**：有 `presets.json` 就按策划顺序读，没有就退化成扫描子目录。

## 接进引擎怎么用

```cpp
#include "respack/ResourcePack.hpp"
using namespace rb::respack;

// 1. 启动时扫一次（assets/presets 里就是交付的 5 套）
std::vector<std::string> issues;
auto packs = scanPacks("assets/presets", &issues);
const ResourcePack& pack = packs.front();

// 2. 建纹理，交给现有的 Renderer 管理（Renderer 只管 GPU 句柄，本模块不管）
Texture clickTex = renderer.loadTexture(pack.texturePath("click").string());
Texture hitFx    = renderer.loadTexture(pack.texturePath("hit_fx").string());

// 3. 音符尺寸：按贴图自身宽高比，不要统一写死高度。
//    像素危机是 1500x1500 方画布，nomo/樱是 1000x100 长条，
//    共用固定高度会把方包压成一条线。
float aspect = noteAspectRatio(*pack.texture("click"));

// 4. 判定特效：算出当前该画第几帧，以及这一帧在图集中的 UV
float elapsed = songTime - judgeTime;
if (!hitFxFinished(pack.config, elapsed)) {
    int frame = hitFxFrameAt(pack.config, elapsed);
    UvRect uv = hitFxFrameUv(pack.config, hitFx.width(), hitFx.height(), frame);
    // -> 给 Renderer::drawImage 的 ImageOptions 增加 srcRect 支持即可
}
// hitFxScale / hitFxRotate 也在 pack.config 里，星遗物的特效是旋转放大的

// 5. 判定文字颜色跟包走，这是"换皮像不像"的关键
float rgb[3];
colorToRgb(pack.config.colorPerfect, rgb);
```

**需要 harness 配合的一处小改动**：`Renderer::drawImage` 目前不支持源矩形（`Renderer.cpp` 的 `drawImageQuad` 里 UV 是整图 0..1）。要播放 `hit_fx` / `hold` 序列帧，需要在 `ImageOptions` 里加一个可选 `srcRect`，本模块已经把算好的 `UvRect` 准备好了。这是唯一的渲染层依赖，其余全部独立。

## 编译与自检

在仓库根目录（MinGW64 g++ 16.2 验证）：

```bash
g++ -std=c++20 -O2 -Wall -Wextra -Isrc -Ithird_party/nlohmann \
    tests/respack_tests.cpp src/respack/ResourcePack.cpp -o build/respack/respack_tests.exe

# 只跑解析与几何（34 项，不需要素材）
build/respack/respack_tests.exe

# 连真实预设一起校验（221 项）
build/respack/respack_tests.exe "D:/RasterBeat/assets/presets"
```

实测输出：

```
  OK  frosted-glass   YN                       hitFx  5x12  atlas  50x50   1089x100
  OK  pixelcrisis     XiKeZaI                  hitFx  5x4   atlas  30x150  1500x1500
  OK  mika            崩坏破碎之境 × White-clove hitFx 20x3   atlas 140x225  1109x607
  OK  sakura          XingLuELEC               hitFx  8x8   atlas  50x50   1000x100
  OK  relics-of-stars narase_KASI              hitFx  8x8   atlas  70x130   1060x130

221 checks, 0 failures
```

自检覆盖了每套包的：图集网格、holdAtlas 两种尺寸、判定色、旋转/紧凑/隐藏粒子开关、作者署名、封面、9 张贴图存在性、3 个打击音存在性。

## 还没做的（明确边界）

- **没有改 harness 任何已有文件**，避免和正在工作的 harness 进程冲突。
- **没有做整包构建**：仓库缺 CMakeLists，且 `App.hpp` 多个实现仍是桩，硬凑一个构建系统会和 harness 的工作重叠。等它有构建系统后，把 `src/respack/ResourcePack.cpp` 加进源文件列表即可。
- **没有做预设切换 UI**：需要 harness 决定放在设置页还是选歌页。
- **没有内置进正式发行包**：5 套都是社区个人作品，再分发需要作者书面许可，逐包条款见 `assets/presets/README.md`。
