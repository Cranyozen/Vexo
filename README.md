<p align="center">
  <img src="doc/vexo-banner.svg" alt="Vexo · 三维模型查看与转换" width="100%">
</p>

# Vexo

Vexo 是一款轻量级、跨平台的桌面端三维模型查看与转换工具，支持打开 CAD、网格及三维场景文件，进行视图浏览、结构检查、尺寸测量及格式转换。

Vexo 是基于开源项目 [Fougue Mayo 0.10.0](https://github.com/fougue/mayo) 的非官方衍生版本，遵循 BSD 2-Clause 许可。相较上游版本，主要增加了中文界面、深色与浅色主题、多标签页、带缩略图的最近文件首页、交互测量增强及文件关联设置，并针对大型 STEP 文件与部分特殊格式优化了读取流程。

**适用场景**：模型快速预览、尺寸检查、装配结构查看、批量格式转换及预览图生成。

**不适用场景**：建模、特征编辑、装配设计，以及完整还原 SolidWorks 或 Blender 工程。

[Windows 编译](#windows-编译) · [Linux 编译](#linux-编译) · [项目主页](https://github.com/Cranyozen/Vexo) · [问题反馈](https://github.com/Cranyozen/Vexo/issues) · [发行版](https://github.com/Cranyozen/Vexo/releases) · [自动构建](https://github.com/Cranyozen/Vexo/actions)

![Vexo 中文界面中同时打开 STEP、glTF、3MF 和 STL 样例，当前显示 STL 齿轮模型](doc/vexo-model-view-88388a4c.png)

## 快速开始

### 获取程序

- 发行包由 GitHub Actions 自动构建。推送 `v*` 标签后，构建产物将发布至 [Releases](https://github.com/Cranyozen/Vexo/releases)；日常构建产物可在 [Actions](https://github.com/Cranyozen/Vexo/actions) 页面下载。
- **Windows**：运行 `Vexo-<版本>-Windows-x64-Release-Installer.exe` 并按向导安装，或解压 `Vexo-<版本>-Windows-x64-Release.zip` 后直接运行 `vexo.exe`。解压包须保留 `runtime/`、DLL、Qt 插件及 `LICENSE`，不可仅复制可执行文件。
- **Linux**：Ubuntu 26.04 的 `.deb` 包使用 `sudo apt install ./Vexo-...deb` 安装；AppImage 需先执行 `chmod +x`。若系统未安装 FUSE，可将 `--appimage-extract-and-run` 作为首个选项。AppImage 通过 `--convert` 调用命令行转换器。
- **macOS**：解压后得到 `vexo.app`。当前采用 ad hoc 签名，尚未经过 Apple 公证。
- Windows CI 和本地 Windows 预设均构建命令行转换器 `vexo-conv`。

### 打开与浏览模型

- 支持拖入多个模型，或按 **Ctrl+O** 打开文件。
- 首页展示最近文件。按 **Ctrl+F** 可按文件名或路径筛选，仅有一个匹配项时按回车即可打开；使用 **Ctrl+滚轮**或 **− / +** 调整缩略图大小，点击百分比可恢复默认大小。
- 在“选项 → 文件打开方式”中可开启[文件管理器预览](#文件管理器预览)，让 Windows 资源管理器或支持标准缩略图缓存的 Linux 文件管理器复用首页预览图。
- 模型在标签页中打开。点击标签可切换，点击 **×** 或按鼠标中键可关闭。
- 默认鼠标操作：左键拖动旋转，右键拖动平移，滚轮缩放，**Ctrl+左键**框选缩放。
- 视图立方体：点击面、棱或角可切换视角；对齐后再次点击当前居中的面、棱或角可翻转 180°。点击上下左右箭头绕对应轴旋转 90°，对齐到棱方向时再点会翻转 180° 到对棱；逆时针/顺时针箭头绕视线轴旋转 90°。等轴视角下上下左右箭头隐藏。
- **Alt+0** 展开或收起左侧栏。
- “显示”菜单可切换正交/透视投影、显示模式及原点三轴等；“窗口”菜单可切换全屏；“工具”菜单可将当前视图保存为图片、检查 XDE（查看 CAD 文档的属性与结构）及打开选项。

### 外观主题

- 打开“选项 → 应用程序”，在“外观主题”中选择“深色”“浅色”或“跟随系统”。外观更改立即生效，点击“取消”可恢复原主题，默认使用深色。
- 浅色主题采用冷调瓷白表面、石板灰文字与钴蓝强调色，选中态使用柔和的浅蓝底和深蓝文字；并同步适配标题栏、菜单图标、首页卡片、属性表、测量面板及 3D 视口背景。
- 命令行可用 `--theme dark|light|followSystem|classic` 临时覆盖已保存的配置；`classic` 为兼容保留的旧版外观。

## 功能说明

### 结构查看、剖切与爆炸

- 左侧模型树：通过勾选或取消勾选显示、隐藏零件或组件；选中后可查看属性。
- 视口工具栏：提供网格、剖切面、爆炸装配及测量功能。
- 显示模式、投影方式及原点三轴等可在“显示”菜单中切换。

### 测量

点击尺子图标进入测量模式。自动模式下，先点击一个元素查看其属性；按住 **Shift** 点击第二个元素，可获取中心距、最小距离、最大距离（≈）及 XYZ 分量等结果。不按 **Shift** 点击第三个元素时，选择会重置为仅该元素，从而重新开始测量；也可点击“清除测量”重置。

也可手动选择测量类型：顶点位置、圆心、圆直径、最小距离、中心距、角度、长度、面积、包围盒。

长度、角度、面积及体积单位均可切换；小数位可设置为 0–6 位或跟随全局设置。勾选“在模型上显示 XYZ”后，模型上将以红、绿、蓝标示各分量。

说明：最大距离为采样估算值，因此以 ≈ 标示；小数位设置仅影响显示；网格模型的圆弧与曲面由三角形推断，精度受网格密度影响。如需精确几何结果，建议优先使用 STEP 格式。

![测量 cube.step 的两个相邻面，中心距为 7.07 mm，X 分量为 0 mm，Y、Z 分量各为 5 mm](doc/vexo-measure.png)

## 支持的文件格式

### 可打开与预览的格式

在启用 Assimp 的 Windows x64 版本中，以下 18 类格式的 19 个样例均已通过“导入 + 首页缩略图渲染”测试。测试时，各样例均由同一程序的后台模式读取并输出 PNG。该测试仅表明上述扩展名及样例版本可读取并生成预览图，不代表编辑、动画、材质及导出功能均得到完整支持。

| 类别 | 格式与扩展名 |
| --- | --- |
| 工程模型 | STEP `.step` `.stp`、IGES `.iges` `.igs`、OpenCascade BREP `.brep`、DXF `.dxf` |
| 网格与打印 | STL `.stl`、OBJ `.obj`、PLY `.ply`、OFF `.off`、AMF `.amf`、3MF `.3mf` |
| 三维场景 | glTF `.gltf` `.glb`、VRML `.wrl` `.vrml`、FBX `.fbx`、3DS `.3ds`、Collada `.dae`、X3D `.x3d`、DirectX `.x`、Blender `.blend` |

- 首页使用 912 × 576 的透明 PNG 缩略图。背景随主题切换，无需重绘模型。DXF 使用俯视图，其他格式默认使用等轴视图。
- 小于 128 MiB 的文件可在后台更新过期缩略图。达到或超过 128 MiB 的模型仅在打开时复用已加载的场景生成缩略图，首页不会为预览单独加载大模型。没有可用缩略图时显示文件图标。
- 启用 Assimp 的 OCCT 7.9 构建可解码外部二进制缓冲区中的 KHR / EXT Meshopt 压缩数据，支持静态网格预览。仅含动画的 glTF、仅含相机或灯光的 Collada 会在模型树显示条目，视口没有可渲染网格。
- Linux 构建脚本启用 OCCT 的 Draco 解码，可打开使用 `KHR_draco_mesh_compression` 的 glTF 和 GLB 文件。使用其他 OCCT 构建时，解码能力取决于 `USE_DRACO` 选项。
- glTF 与 OBJ 的外部资源须保持原有相对路径。实测带贴图的 GLB 样例在预览中采用中性材质回退，未还原原始纹理；仅修改外部资源不会触发缓存刷新。
- 拓竹 3MF 的兼容导入仅用于几何预览，不还原切片、打印参数及耗材涂色。Blender 样例来自 2.48 版本，新版文件的兼容性取决于 Assimp。
- 服装格式 `.zpac` 与 SOLIDWORKS `.sldprt` / `.sldasm` 属于特殊或实验性支持，详见下文。

![Vexo 最近文件首页，按五列展示 18 类格式的 19 条虚构演示记录](doc/vexo-recent-files-876d4d3c.png)

### 可导出与转换的格式

- **图形界面**：选中待导出的对象，点击“导出选中项”，然后选择格式与文件名。
- **命令行**：`vexo-conv` 读取输入文件，并通过 `-e` 指定输出文件；`-e` 可重复使用，以一次导出多种格式。
- 可导出格式包括 STEP、IGES、BREP、STL、OBJ、glTF/GLB、VRML、PLY、OFF 及图片（PNG、JPEG 等）。实际可用格式取决于构建时启用的 OCCT、gmio 及相应读写器；AMF 导出仅在启用 gmio 时可用，标准 CI 包未启用该可选写入器。
- DXF、3MF、FBX、3DS、Collada、X3D、DirectX、Blender、ZPAC、SLDPRT/SLDASM 当前仅支持只读导入，不支持导出；其中 ZPAC 还依赖 Qt 私有 ZIP 接口。
- 导出并非“无损另存为”，材质、纹理、动画及装配结构等信息可能丢失或被简化。处理重要文件时，应保留源文件并检查导出结果。

## 命令行转换

`vexo-conv` 适用于批量转换，运行时不打开图形界面。Windows 下可执行文件为 `vexo-conv.exe`；Ubuntu `.deb` 安装后为 `vexo-conv`；macOS 位于 `vexo.app/Contents/MacOS/vexo-conv`；AppImage 通过 `--convert` 调用。

```powershell
# 将单个 STEP 文件转换为 STL
.\vexo-conv.exe .\input.step -e .\output.stl

# 从同一输入文件同时导出两种格式
.\vexo-conv.exe .\input.step -e .\output.stl -e .\output.brep

# 查看帮助与系统信息
.\vexo-conv.exe --help
.\vexo-conv.exe --system-info
```

常用选项：

| 选项 | 作用 |
| --- | --- |
| `-e, --export <文件>` | 指定输出文件，可重复使用 |
| `-u, --use-settings <INI>` | 使用指定的 INI 设置文件进行转换 |
| `-c, --cache-settings` | 缓存 `-u` 指定的设置，供后续默认使用 |
| `-w, --write-settings-cache <INI>` | 将当前设置写入 INI 文件 |
| `--log-file <文件>` | 将日志写入文件 |
| `--no-progress` | 不显示进度 |
| `--system-info` | 显示版本、依赖库及可用格式后退出 |

## 文件打开方式

### 在程序中设置

打开“选项 → 文件打开方式”，点击任一行可查看格式全名及用途。可勾选多个扩展名，也可通过搜索后使用“全选”“清空”进行批量调整。本页按钮立即生效；底部的“确定”不会提交文件关联，“取消”也不会撤销已执行的操作。

- **设为默认打开方式**：为已勾选的类型发起系统默认应用设置，并保留其他已注册类型。Windows 将打开系统默认应用页面，需选择 Vexo 并确认对应扩展名。
- **应用注册更改**：在 Windows 与 Linux 上注册已勾选的类型，并移除已取消勾选的类型；也可用于刷新注册信息与图标。
- Windows 仅写入当前用户的注册表。移动程序后，须在新位置重新勾选所需类型。资源管理器图标与缩略图受系统缓存影响；Vexo 首页缩略图不依赖资源管理器扩展。
- Linux 使用当前用户的桌面应用目录，依赖 `desktop-file-utils` 与 `xdg-utils`。相同文件类型的扩展名将一并设置。
- macOS 由 Vexo.app 声明支持的格式，注册按钮可刷新 Finder 的识别结果。可在“显示简介 → 打开方式”中选择 Vexo，再点击“全部更改”设为默认。

注册完成后，可右键点击模型并选择“打开方式 → Vexo”。如需双击直接打开，须在系统中将 Vexo 设为默认应用。移除注册前，请先为相关文件指定其他默认应用。

### 文件管理器预览

打开 **工具 → 选项 → 文件打开方式**，勾选页面顶部的预览选项。开关默认关闭，切换后立即生效，独立于下方的打开方式列表。无需将 Vexo 设为默认应用。

Vexo 会同步最近文件中仍有效的透明 PNG，之后在首次打开模型或首页更新预览图时同步新图。浏览文件夹不会启动 Vexo、导入模型或触发三维渲染，也不会在模型目录生成附属文件。没有预览图或模型已更新时，可用 Vexo 打开一次，等首页显示新图后刷新文件夹。关闭共享后，桌面系统可能继续显示已缓存的缩略图。

| 平台 | 使用方式与限制 |
| --- | --- |
| Windows x64 | 勾选“在资源管理器中显示模型缩略图和预览窗格图像”。切换到大图标或超大图标，或按 **Alt+P** 打开预览窗格后选中模型。若没有缩略图，检查文件夹选项中是否启用了“始终显示图标，从不显示缩略图”。 |
| Linux | 勾选“将已有的模型预览图写入文件管理器缩略图缓存”。按 [freedesktop.org 标准](https://specifications.freedesktop.org/thumbnail/latest/)写入当前用户的 `$XDG_CACHE_HOME/thumbnails`（默认 `~/.cache/thumbnails`）。实际显示取决于文件管理器对文件类型和共享缓存的支持，以及预览设置。 |
| macOS | Finder 支持 [Quick Look 缩略图扩展](https://developer.apple.com/documentation/quicklookthumbnailing/providing-thumbnails-of-your-custom-file-types)。需要按文件类型标识符声明支持范围并让扩展访问缓存，当前应用包尚未包含此扩展。 |

Windows 构建将 `vexo-preview.dll` 放在 `vexo.exe` 旁。启用时，仅为当前用户注册[缩略图](https://learn.microsoft.com/en-us/windows/win32/shell/thumbnail-providers)和[预览窗格](https://learn.microsoft.com/en-us/windows/win32/shell/preview-handlers)组件，逐项跳过已有其他提供程序的扩展名。便携版移动或删除前请先取消勾选，移动后可重新启用。安装版卸载时自动注销属于该安装的组件。

Windows 缓存位于 `%LOCALAPPDATA%\Vexo\Vexo\cache\explorer`，每个渲染版本最多保留 256 张图。扩展先按文件大小和修改时间查找候选图，再抽样读取模型的开头、中间和末尾（共不超过 12 KiB）进行匹配。仅外部贴图变化，或文件大小、时间和抽样内容均未变化时，旧图可能仍然匹配。

### Windows 一键注册脚本

双击 [register-vexo.cmd](scripts/windows-local/register-vexo.cmd)，或在项目根目录运行：

```powershell
.\scripts\windows-local\file-associations.ps1
```

脚本会将 23 个常用扩展名（含 `.stp`、`.igs`、`.vrml` 等别名）注册到当前用户的“打开方式”，并保留已有默认应用。移动程序后须重新运行。撤销注册：

```powershell
.\scripts\windows-local\file-associations.ps1 -Unregister
```

脚本只管理“打开方式”。资源管理器预览请通过上方的[独立开关](#文件管理器预览)启用或关闭。

## 大文件与 STEP

默认情况下，打开 STEP 文件会读取颜色与图层。针对大型单文件装配体，Vexo 提供以下优化：

- **近似线框预览**：单独打开超大 STEP 文件且未命中缓存时，加载窗口会尝试并行显示近似三维线框。左键拖动旋转，右键平移，滚轮缩放。线框仅用于查看布局，曲线以端点连线近似，闭合曲线可能被省略；完整模型就绪后再进行测量与导出。该功能适用于 512 MiB 至不足 2 GiB、带显式装配变换的部分 AP203 文件；检测到隐藏项、外部引用或不支持的结构时，将继续常规加载。
- **并行转换**：使用 OCCT 7.9 时，符合条件的 Creo 大型装配体会自动并行转换独立实体与曲面；遇到共享拓扑时回退至常规转换。图层关联密集的复合体保留源文件的产品分组，即使开启自动展开，也不会拆分为单独的树节点，因此可单独选择的零件数量可能减少。
- **缓存**：各读取模式使用独立缓存。开启自动展开时，符合条件的大型 STEP 文件会保存展开后的装配结构；旧缓存首次使用时会升级，此后重新打开可跳过展开。大型场景拖动时，投影小于 12 像素的零件可能暂时不可见，松开鼠标后恢复。
- **快速检查选项**：仅对当前进程打开的所有 STEP 文件生效，普通启动时恢复默认设置。

```powershell
.\vexo.exe --step-no-layers "$HOME\Downloads\RMUC2026_V2.0.0.stp"
.\vexo.exe --fast-step "$HOME\Downloads\RMUC2026_V2.0.0.stp"
```

`--step-no-layers` 保留零件与面的直接配色，跳过图层及其可见性规则，因此隐藏对象可能显示出来。`--fast-step` 还会跳过配色。需要图层、保真导出或正式测量时，请使用默认模式重新打开源文件。

大文件首次加载可能耗时较长，并占用较多内存。实测数据及更多细节见 [性能记录](doc/performance.md)；其中数据来自特定机器与样本，不代表所有文件。

## 实验性与特殊格式

### SOLIDWORKS 零件与装配体（实验性）

可拖入或按 **Ctrl+O** 打开部分 `.SLDPRT`、`.SLDASM` 文件。该功能并非完整的 SolidWorks 支持，可读取的内容取决于文件保存的数据。

- **可读取内容**：部分 SW2022 单实体零件可恢复为精确实体；装配体按缓存中的组件路径生成树，保留实例编号，并可单独显示或隐藏组件。复杂曲面与交线可能仅能近似，验证未通过时将回退至显示网格。
- **信息损失**：不恢复特征树、配合、任意裁剪曲面或历史分支；自定义纹理、显示状态覆盖及无几何文件夹无法完整恢复；同名不同配置的重复实例可能混用几何；隐藏组件在导出时仍可能包含在内。网格模式下的测量精度受离散程度限制。
- **限制**：文件大小上限为 512 MiB，解压缓存上限为 256 MiB，原始条带顶点上限为 300 万，展开后顶点上限为 600 万。没有显示缓存且无法读取精确几何的文件将无法打开。
- **曲面预览**：设置 `$env:VEXO_SW_SPLINE_PREVIEW='1'` 后启动新的 Vexo 进程，可仅导入匹配的开口面壳（针对耐烧舵机样本）；设为 `0` 并重启可恢复默认实体读取。无法验证边界时自动回退至显示网格。

<details>
<summary>技术细节与验证命令</summary>

- 对 SW2022 默认配置中满足条件的单实体零件，读取器优先从 Parasolid 分区读取解析几何。当前支持由同轴完整圆边、平面、圆柱面及部分圆锥面围成的剖面；部分带直线多边形外轮廓、整圆偏心孔或盲孔的零件也可恢复为精确实体。选择圆直径或圆心工具后，可直接点选圆柱面，圆心位于轴向中截面；曲面面积可通过面积工具读取。
- 耐烧舵机样本默认恢复为 86 面闭合实体。读取器依据保存的显示网格包围盒与体积筛选候选实体，仅在唯一匹配时采用。支持平面、圆柱面及部分 B 样条面上的 UV 样条裁剪。对于正交圆柱的局部交线，先沿母线求交，再以样条插值并抽样检查两侧曲面残差；该交线为数值近似。
- 实验性 NURBS 路径按齐次坐标解释正权重控制点，可处理三维边界、UV 曲线及单环曲面；跨接缝的相邻 UV 边按整周期平移。自由曲面求交仅接受可由两个不同端点唯一确定且通过残差抽查的开放分支；闭合交线、多解及无法验证的实体会回退至显示网格。新增能力使用 `scripts/check-sw-nurbs.cpp` 中的合成 XT 节点测试，仍需真实含权重的 SLDPRT 验证。
- 颜色、透明度及部分贴图会尽量转换为 XCAF 材质；光泽度与金属感为近似值。Windows 版会尝试从 `%ProgramFiles%/SOLIDWORKS Corp/SOLIDWORKS/data/Images/shaders` 读取螺纹贴图 `diffuse/thread.png` 与铸造表面法线贴图 `surfacefinish/cast.dds`；缺少资源时仍显示基础颜色。贴图坐标为近似值，导出模型可能包含本机贴图。
- 解压使用 [zlib 1.3.1 的 puff](https://github.com/madler/zlib/tree/v1.3.1/contrib/puff)，许可见 [puff.h](src/io_sldprt/puff/puff.h)。
- 验证实体与局部曲面导出：`node scripts/check-sw-spline.mjs build/Release/vexo-conv.exe "耐烧舵机.SLDPRT"`。

</details>

### ZPAC（CLO / Marvelous Designer）

`.zpac` 是 CLO / Marvelous Designer 保存的三维服装文件。Vexo 可读取其中的三角网格、面料底色、透明度及外部 BaseColor 贴图，用于查看，不用于重新模拟或生产。

- 请先从 RAR 中解压出 `.zpac`。文件及解压后的 PAC 大小上限均为 256 MiB。
- 导入时将 Y 向上转换为 Z 向上。暂不支持四边形裁片、重新模拟，以及法线、粗糙度等额外贴图。
- 将外部 `*_BaseColor.png` 或 `*_BaseColor.jpg` 与 ZPAC 置于同一目录。存在多张时，仅采用以模型文件名加下划线开头的首张；没有匹配项时不加载贴图。
- 默认读取裁片 `baTex` 与 `m3LtoUV`；UV 引导框无效时按 1000 × 1000 处理。

<details>
<summary>图集重新排版时的取图范围设置</summary>

若外部图集经过重新排版，可在 ZPAC 同目录下放置同名 `.uv.json` 文件。键为从 0 开始的面料编号，值依次为左下角 U、左下角 V、宽、高，单位为整图比例。每块裁片将独立映射至该矩形。

</details>

### 拓竹 3MF

拓竹 3MF 的兼容导入用于几何预览，不还原切片、打印参数及耗材涂色。拓竹跨文件 3MF 兼容导入与 ZPAC 导入依赖 Qt 私有 ZIP 接口；配置阶段会检查头文件与链接符号，缺失时仅保留 Assimp 标准 3MF 导入并输出警告，ZPAC 不可用。

## 构建

### 从源码开始

[Windows 编译](#windows-编译) · [Linux 编译](#linux-编译) · [增量构建与排错](#增量构建与排错)

以下步骤构建 Release 版查看器、命令行转换器和单元测试。已有源码时直接进入含 `CMakeLists.txt` 的仓库根目录。首次下载时先安装 Git（Ubuntu 可用 `sudo apt update && sudo apt install git`），然后执行：

```sh
git clone https://github.com/Cranyozen/Vexo.git
cd Vexo
```

两端都使用 `build/`。Windows 与 WSL 请分别克隆源码，避免共用含有绝对路径和编译器信息的 CMake 缓存。以下命令均从各自仓库根目录执行。

| 目标 | Windows x64 | Linux |
| --- | --- | --- |
| 图形查看器 | `build/Release/vexo.exe` | `build/vexo` |
| 命令行转换器 | `build/Release/vexo-conv.exe` | `build/vexo-conv` |
| 单元测试 | `build/Release/test-vexo.exe` | `build/test-vexo` |

### Windows 编译

#### 1. 安装工具链和 Qt

1. 在 Visual Studio Installer 中为 Visual Studio 2022 或更新版本安装“使用 C++ 的桌面开发”，确认包含 MSVC x64 工具集、Windows SDK 和适配所用 Visual Studio 的 CMake（预设至少需要 3.21）。
2. 用 Qt 安装器安装 Qt 6.8.3 的 **MSVC 2022 64-bit** 组件，包含 Qt Base、SVG 和 Qt Tools。MinGW 版不能与这里的 MSVC 开发包混用。
3. 打开 **Developer PowerShell for Visual Studio**，进入仓库根目录。下文使用 PowerShell，命令需在同一窗口执行。将第一行改为实际 Qt 安装路径。

```powershell
$qt = 'C:\Qt\6.8.3\msvc2022_64'
$env:Path = "$qt\bin;$env:Path"
$env:CMAKE_PREFIX_PATH = "$qt;$env:CMAKE_PREFIX_PATH"
Get-Command cl, cmake, qmake
cmake --version
qmake -v
cmake --list-presets
```

确认 `qmake -v` 指向 Qt 6.8.3，预设列表中有 `windows-ci`。如果环境变量 `CMAKE_GENERATOR` 指向 Ninja，请在当前窗口用 `Remove-Item Env:CMAKE_GENERATOR` 取消覆盖，让 CMake 选择 Visual Studio 生成器。

#### 2. 下载并校验 OpenCascade 和 Assimp

以下命令使用 [Windows CI](.github/workflows/ci_windows.yml) 的 x64 开发包和 SHA-256 校验值，解压到 Git 忽略的 `deps/`。已有相同 SDK 时可跳过下载，在下一步填写实际路径。保留 OpenCascade 压缩包中的第三方库目录及其相对位置。

```powershell
$packages = @{
    'OpenCASCADE-7.9.3-vc14-64.zip' = '37e6ed3d71557f877747de51274511dfb20a4843930e7109d1dfe26c4a83b148'
    'assimp-6.0.5.zip' = '7f4fbcbbc9d04d88a790e12bde60c4ffe1f46dd6c40cec8ce8b36f80c11e175a'
}
New-Item -ItemType Directory -Force deps | Out-Null
foreach ($name in $packages.Keys) {
    $file = "deps/$name"
    Invoke-WebRequest "https://www.fougue.pro/share/bin/$name" -OutFile $file -ErrorAction Stop
    if ((Get-FileHash $file -Algorithm SHA256).Hash -ne $packages[$name]) {
        throw "校验失败，停止解压 $name"
    }
    Expand-Archive -LiteralPath $file -DestinationPath deps -ErrorAction Stop
}
```

#### 3. 配置并编译

[windows-ci 预设](CMakePresets.json) 统一指定 x64、Release、Assimp、测试和运行库复制选项。只需指定本机 SDK 路径。OpenCascade 指向含 `env.bat` 的目录，Assimp 指向含 `assimpConfig.cmake` 的目录。

```powershell
$occ = "$PWD/deps/OpenCASCADE-7.9.3-vc14-64/opencascade-7.9.3"
$assimp = "$PWD/deps/assimp-6.0.5/lib/cmake/assimp-6.0"
Get-Item "$occ/env.bat", "$assimp/assimpConfig.cmake" -ErrorAction Stop
cmake --preset windows-ci "-DOpenCASCADE_DIR=$occ" "-Dassimp_DIR=$assimp"
if ($LASTEXITCODE) { throw 'CMake 配置失败' }
cmake --build --preset windows-ci --parallel 4
if ($LASTEXITCODE) { throw '编译失败' }
```

#### 4. 测试、转换和启动

测试程序需要 Qt 的 `bin` 在 `PATH` 中。下面在子进程内将临时目录设为构建目录，测试完成后自动恢复原环境。

```powershell
cmd /c 'cd build && set "TEMP=%CD%\build" && set "TMP=%CD%\build" && Release\test-vexo.exe -o utests-output.txt'
$testStatus = $LASTEXITCODE
Get-Content build/utests-output.txt -Tail 12
if ($testStatus) { throw '测试失败，请检查 build/utests-output.txt' }

.\build\Release\vexo-conv.exe --no-progress tests/inputs/cube.step -e build/check.stl
if ($LASTEXITCODE -or !(Get-Item build/check.stl).Length) { throw 'STEP 转换失败' }
.\build\Release\vexo.exe tests/inputs/cube.step
```

查看器应显示立方体。日常运行可直接打开 `build/Release/vexo.exe`，保留同目录 DLL 和插件。分发时参考 Windows CI 的打包任务，在 `build/deploy/` 暂存文件并运行 `windeployqt`。

### Linux 编译

#### 1. 安装 Ubuntu 依赖

以下命令对应 [Linux CI](.github/workflows/ci_desktop.yml) 的 Ubuntu 26.04 x64 和 ARM64，使用系统提供的 Qt 6 和 Assimp，并从官方源码构建 OpenCascade 7.9.3。两种架构均在目标系统上原生编译。其他发行版需按包管理器调整软件包名。

```bash
sudo apt-get update
sudo apt-get install -y build-essential git cmake ninja-build pkg-config curl \
  qt6-base-dev qt6-base-private-dev qt6-svg-dev qt6-svg-plugins \
  libqt6opengl6-dev libqt6waylandclient6 libqt6wlshellintegration6 \
  libegl-dev libopengl-dev libxcb-cursor0 libfontconfig-dev \
  libfreetype-dev libfreeimage-dev rapidjson-dev libdraco-dev libassimp-dev zlib1g-dev \
  xvfb xauth libgl1-mesa-dri locales
sudo localedef -i fr_FR -f ISO-8859-15 fr_FR.ISO-8859-15
```

`localedef` 生成测试所需的法语区域设置，不改变默认语言。制作 DEB 和 AppImage 时另装 `dpkg-dev`、`patchelf` 和 `squashfs-tools`。

#### 2. 构建 OCCT 和 Vexo

以下脚本下载并校验 OCCT 7.9.3 官方源码，以 `USE_XLIB=OFF` 和 `USE_OPENGL=ON` 构建桌面 EGL 版本。默认安装到仓库下的 `deps/occt`，仅首次构建需要执行。离线时可设置 `OCCT_SOURCE` 指向同版本的源码目录。已有 EGL 版 OCCT 7.9.3 时可以跳过脚本，将 `OpenCASCADE_DIR` 指向其 CMake 配置目录。

```bash
CMAKE_BUILD_PARALLEL_LEVEL=4 bash scripts/build-occt-linux.sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DOpenCASCADE_DIR="$PWD/deps/occt/lib/cmake/opencascade" \
  -DCMAKE_DISABLE_FIND_PACKAGE_Qt5=ON \
  -DVexo_BuildApp=ON -DVexo_BuildConvCli=ON \
  -DVexo_BuildPluginAssimp=ON -DCMAKE_REQUIRE_FIND_PACKAGE_assimp=ON \
  -DVexo_BuildTests=ON
cmake --build build --parallel 4 --target vexo vexo-conv test-vexo
```

配置日志应列出 Qt 6、OpenCascade 和 Assimp 版本，结尾显示 `Build files have been written to`。如果依赖安装在自定义位置，在配置命令中追加 `-DCMAKE_PREFIX_PATH="/opt/qt6;/opt/occt;/opt/assimp"`，将示例路径替换为实际安装前缀。

#### 3. 运行测试和示例

```bash
xvfb-run -a ctest --test-dir build --output-on-failure --no-tests=error
./build/vexo-conv --no-progress tests/inputs/cube.step -e build/check.stl
test -s build/check.stl && ls -lh build/check.stl
```

测试通过时 CTest 会显示 `100% tests passed`。在带桌面环境的终端中启动查看器：

```bash
./build/vexo tests/inputs/cube.step
```

#### 原生 Wayland 渲染

Linux 构建要求 OCCT 7.9.3 使用桌面 EGL。Vexo 直接链接官方 `TKOpenGl`，CMake 检测到启用了 `USE_XLIB` 的 GLX 版 OCCT 时会停止配置。请使用上面的脚本构建，并将 `OpenCASCADE_DIR` 指向新的 SDK。

在 Wayland 下，Qt 与 OCCT 共用 EGL 上下文，直接绘制到 `QOpenGLWidget` 的帧缓冲区，无需 XWayland 或 `DISPLAY`。缩略图和命令行图片导出使用独立的无窗口 EGL 上下文。

在 X11 桌面上仍可用 `-platform xcb` 启动，渲染同样使用 EGL。系统 Qt 和 OpenGL 库可能间接链接 `libX11`、`libxcb` 或 `libGLX`。这些客户端库可以在未运行 XWayland 的环境中加载。

在 Wayland 会话中可以取消 X11 显示变量进行验证。

```bash
env -u DISPLAY QT_QPA_PLATFORM=wayland ./build/vexo tests/inputs/cube.step
env -u DISPLAY QT_QPA_PLATFORM=wayland ctest --test-dir build --output-on-failure
env -u DISPLAY -u WAYLAND_DISPLAY ./build/vexo-conv --no-progress tests/inputs/cube.step -e build/cube.png
```

无桌面的服务器可以只运行测试和转换命令。WSL 中交互查看模型需要可用的图形显示环境，例如 WSLg。

### 增量构建与排错

修改 C++ 源码后，在仓库根目录执行对应平台的构建命令即可。修改 SDK 路径或构建选项时，先重新执行配置步骤。

| 任务 | Windows PowerShell | Linux Bash |
| --- | --- | --- |
| 增量编译 | `cmake --build --preset windows-ci --parallel 4` | `cmake --build build --parallel 4` |
| 只编译查看器 | `cmake --build --preset windows-ci --target vexo` | `cmake --build build --target vexo` |
| 清理后重编 | `cmake --build --preset windows-ci --clean-first --parallel 4` | `cmake --build build --clean-first --parallel 4` |

- **提示生成器或源码目录不匹配**。关闭正在运行的查看器，将旧 `build/` 改名备份，再从配置步骤开始。`--clean-first` 会保留 CMake 缓存。
- **找不到 Qt 或加载了错误版本**。核对 Windows 的 `Get-Command qmake`、`qmake -v` 和 `CMAKE_PREFIX_PATH`。Linux 检查开发包是否已安装。拓竹跨文件 3MF 和 ZPAC 需要与 Qt 版本匹配的私有头文件，检查配置日志中的 `Bambu 3MF and ZPAC support`。
- **Windows 缺少 DLL**。先构建全部目标，让查看器的构建后步骤复制依赖。确认 SDK 与程序均为 x64，并检查 Qt 的 `bin` 是否在当前终端的 `PATH` 中。
- **Linux 提示无法连接显示器**。Wayland 桌面请检查 Qt Wayland 插件和 `WAYLAND_DISPLAY`，并确认没有强制设置 `QT_QPA_PLATFORM=xcb`。X11 桌面请检查 `DISPLAY` 和 `libxcb-cursor0`。无桌面运行测试可安装 `xauth` 和 `xvfb`，使用上面的 `xvfb-run` 命令。
- **编译时内存不足**。将 `--parallel 4` 改为 `--parallel 2` 或 `--parallel 1`。

macOS 的 Qt 6、Homebrew 依赖、编译和打包步骤见 [桌面 CI](.github/workflows/ci_desktop.yml)。各平台任务说明见 [CI 说明](.github/CI_OVERVIEW.md)。

### 自动构建与发行包

| 环境 | 主要工具链 | 产物 |
| --- | --- | --- |
| Windows CI | MSVC x64、Qt 6.8.3、OpenCascade 7.9.3、Assimp 6.0.5 | 发布目录与 `-Release-Installer.exe` 安装程序 |
| Ubuntu 26.04 CI | x64 与 ARM64、Qt 6、OpenCascade 7.9.3 EGL、Assimp | `.deb` 与 AppImage |
| macOS CI | ARM64、Qt 6、OpenCascade 7.9.3、Assimp | `vexo.app` ZIP，ad hoc 签名，未公证 |

Actions 上传的产物遵循 `Vexo-<版本>-<哈希>-<平台>[-Release][-others]`：`<版本>` 取自 `CMakeLists.txt`（如 `0.0.1`），`<哈希>` 为 7 位提交哈希，Release 构建带 `-Release`；安装程序、AppImage 等附加产物再追加 `-Installer`、`-AppImage` 等后缀（`<平台>` 为 `Windows-x64`、`ubuntu-26.04-x64`、`ubuntu-26.04-arm64`、`macos-arm64` 之一）。例如 `Vexo-0.0.1-642c4c4-Windows-x64-Release`、`Vexo-0.0.1-642c4c4-Windows-x64-Release-Installer`、`Vexo-0.0.1-642c4c4-ubuntu-26.04-x64-Release-AppImage`。

推送 `v*` 标签时，[release.yml](.github/workflows/release.yml) 将在 Windows 与桌面构建通过后，将上述包发布至 GitHub Releases。Release 资产同样遵循版本与平台命名，但**不含哈希**且始终包含 `-Release`，例如 `Vexo-0.0.1-Windows-x64-Release.zip`、`Vexo-0.0.1-Windows-x64-Release-Installer.exe`、`Vexo-0.0.1-macos-arm64-Release.zip`、`Vexo-0.0.1-ubuntu-26.04-x64-Release.deb` 与 `Vexo-0.0.1-ubuntu-26.04-x64-Release.AppImage`。日常分支构建仅上传 Actions 产物，不自动发版。

### Windows 安装程序（7-Zip 自解压）

Windows CI 产物 `Vexo-<版本>-<哈希>-Windows-x64-Release-Installer` 提供 7-Zip 自解压安装程序 `Vexo-<版本>-<哈希>-Windows-x64-Release-Installer.exe`（发布资产为 `Vexo-<版本>-Windows-x64-Release-Installer.exe`）。它面向当前用户安装，不需要管理员权限：

- 双击启动后，向导默认安装到 `%LOCALAPPDATA%\Programs\Vexo`，可修改位置；可创建桌面快捷方式、开始菜单快捷方式，并将 23 个常用扩展名注册到当前用户的“打开方式”列表。安装器不会自动更改系统默认应用；之后可在“选项 → 文件打开方式”或 Windows“默认应用”设置中调整。
- 卸载可通过“Windows 设置 → 应用 → 已安装的应用”、开始菜单中的卸载快捷方式或安装目录中的 `uninstall.exe` 完成。卸载会移除本安装目录中的程序文件、快捷方式、文件关联与卸载条目，并保留目录中不属于 Vexo 的文件；勾选“同时删除个人设置、缓存和最近文件记录”时会一并清理这些数据。
- 安装程序是自解压可执行文件：实际程序文件保存在附加的 7z 归档中，内嵌的 7-Zip 精简解压器（`7zr.exe` 26.06）会在点击安装时把文件直接释放到所选安装目录，而不是在启动向导前先解压到临时目录。相关许可说明置于安装目录的 `THIRD-PARTY-NOTICES.txt` 与 `licenses/7-Zip.txt`。
- 安装程序与卸载程序支持简体中文、English、Français 三种界面语言。默认跟随 Windows 显示语言，也可在安装向导右下角的语言下拉框中切换（立即生效），或用 `/LANG=zh|en|fr` 指定；安装时会记住所选语言，卸载程序默认沿用该语言（无记录时跟随系统语言），卸载时同样可用 `/LANG=` 临时覆盖。向导文案、按钮、提示、错误信息与详细步骤日志均随语言切换。
- 点击“安装”或“卸载”后，左下角出现 **“查看详细信息”** 按钮；点击后在同一主窗口内切换到详情页，实时列出目标位置校验、7z 释放、文件与大小统计、安装清单、目录替换/回滚、快捷方式、卸载信息、文件关联及清理等带时间戳的步骤，点击“返回”回到进度/完成页。不会弹出额外窗口。静默模式不显示界面，但同样会将这些步骤写入 `/LOG=<文件>` 指定的日志。

静默安装与卸载示例：

```powershell
# 静默安装到指定目录，不创建桌面快捷方式（英文日志）
.\Vexo-0.0.1-Windows-x64-Release-Installer.exe /S /LANG=en /D="$env:LOCALAPPDATA\Programs\Vexo" /NODESKTOP /NOLAUNCH

# 静默卸载，并删除个人设置、缓存和最近文件记录
& "$env:LOCALAPPDATA\Programs\Vexo\uninstall.exe" /S /PURGEDATA
```

支持的主要开关：

| 开关 | 作用 |
| --- | --- |
| `/S`、`/silent` | 静默安装或卸载，不显示窗口 |
| `/D=<路径>`、`/DIR=<路径>` | 指定安装目录；安装目录必须为绝对路径 |
| `/NODESKTOP` | 不创建桌面快捷方式 |
| `/NOSTARTMENU` | 不创建开始菜单快捷方式 |
| `/NOASSOCIATIONS` | 不注册文件打开方式 |
| `/NOLAUNCH` | 交互安装完成后不默认勾选“立即运行 Vexo” |
| `/RUN` | 静默安装成功后运行 Vexo |
| `/LANG=<zh\|en\|fr>` | 指定界面语言与日志语言；省略时跟随 Windows 显示语言 |
| `/PURGEDATA` | 静默卸载时同时删除个人设置、缓存和最近文件记录 |
| `/LOG=<文件>` | 将详细安装或卸载日志追加写入指定文件 |

本地打包时，在具备 Visual Studio C++ 生成工具与 7-Zip 的环境中执行：

```powershell
.\scripts\windows-installer\build.ps1 -Source out\Vexo-Windows-x64-Release
.\scripts\windows-installer\test-installer.ps1
```

首次构建会下载固定版本的 7-Zip 精简解压器（`7zr.exe` 26.06，缓存于 `out/cache/` 并校验 SHA-256），由 `scripts/windows-installer/build-setup.ps1` 内嵌到安装向导中。实际程序文件经 7z 压缩后附加在安装程序末尾；点击“安装”时，`7zr` 直接将实际程序文件释放到所选安装目录并原子替换旧版本，启动向导本身不再有额外解压过程。产物位于 `out/installer/Vexo-<版本>-Windows-x64-Release-Installer.exe`（CI 上传时会再插入 7 位提交哈希）。可将已有发布目录通过 `-Source` 指向其他路径，或通过 `-SetupExe`、`-UninstallExe` 复用已编译组件。测试脚本会在临时目录中验证静默安装、文件关联、快捷方式、程序启动与格式转换、覆盖升级、静默卸载和清理；需要干净的当前用户 Vexo 注册状态。

## 精简发布包

三端 Release 默认启用体积优化及编译器支持的链接时优化，可通过 `-DVexo_OptimizeSize=OFF` 关闭。Linux 的 DEB 和 AppImage 随包提供 OCCT 7.9.3 EGL 运行库，DEB 使用 XZ 压缩，macOS 在签名前移除本地符号。Windows CI 使用对应版本的 OCCT 源码重新编译 TKService，保留 FreeImage 与 FreeType，关闭视频及 VR 支持。

按 Windows CI 准备好 `build/deploy/` 后，在 Visual Studio x64 开发者 PowerShell 中运行以下命令。将 `$third` 指向包含 `freeimage-*/` 与 `freetype-*/` 的 SDK 目录，并确保 `deps/occt/src`、头文件、导入库及运行库属于同一 OCCT 版本。

```powershell
cmake -S cmake/lean-service -B build-service -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DOCCT_SOURCE=$PWD/deps/occt" "-DOCCT_INCLUDE=$PWD/deps/inc" `
  "-DOCCT_LIB=$PWD/deps/lib" "-DTHIRD_PARTY=$third"
cmake --build build-service
.\scripts\windows-local\package.ps1 -Service build-service/TKService.dll
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-Windows-x64-Release/vexo.exe
.\scripts\windows-local\archive.ps1
```

本地打包的最后一步需要 7-Zip。脚本将发布目录压缩为同级的 `Vexo-Windows-x64-Release.7z`，校验存档完整性，并在超过 25,000,000 字节时发出警告。可通过 `-Package` 指定其他发布目录。为避免混入旧文件，脚本不会更新已有存档。

Windows CI 在发布目录中验证程序启动与 STEP 转换，随后直接上传该目录。下载 GitHub Actions 产物后，解压一次 ZIP 即可运行。

打包脚本检查 TKService 导出符号与 DLL 依赖，保留模型自身的贴图，省去未使用的 OCCT 预设纹理及生成头文件。输出目录必须为新目录，可通过 `-Destination` 指定。缺少重编所需的 SDK 时，可单独运行 `.\scripts\windows-local\package.ps1`，沿用原版 TKService 及其依赖。两种方式均保留原始 `build/deploy`。

### Windows Qt 6 静态精简版

Windows 精简版与 `.github/workflows/ci_windows.yml` 使用相同的 Qt 6.8.3、OCCT 7.9.3 与 Assimp 6.0.5。CI 使用动态 Qt，精简版单独编译静态 Qt，保留桌面 OpenGL、Windows 平台、SVG 图标及 ZIP 私有接口。Qt Network、SQL、打印及部分控件已关闭。构建时脚本会检查 Qt 版本与 Windows CI 是否一致。

在 x64 Visual Studio 开发者 PowerShell 中准备 CMake、Ninja、7-Zip、Python 3.8+、原始 `dist/runtime` 及以下源码。请在仓库根目录运行。

- 将 Qt 6.8.3 的 qtbase、qtsvg 源码 ZIP 解压至 `out/q6`。首次构建需添加 `-BuildQt`，默认 SDK 生成于 `out/q6/sdk`。后续可省略该开关，或通过 `-StaticQt` 指定已构建的 SDK。
- 使用 Windows CI 的 OCCT SDK 与完整源码，源码提交为 `a016080bf6738d6aeae020badee4e888ad1540a5`，默认解压至 `out/q6/OCCT-a016080bf6738d6aeae020badee4e888ad1540a5`，可通过 `-OcctSource` 覆盖。SDK 中的 `opencascade-7.9.3` 与 `3rdparty-vc14-64` 应位于同一目录。
- 将 Assimp 6.0.5 源码解压至 `out/assimp-6.0.5`。传入 `-AssimpSource` 时仅编译项目使用的十个导入器，包括 ZPAC 内部的 OBJ 和 glTF 图元兼容读取器；省略时使用 `deps/assimp-6.0.5` 的动态库。

```powershell
$third = "$PWD/OpenCASCADE-7.9.3-vc14-64/3rdparty-vc14-64"
.\scripts\windows-local\build-compact.ps1 -BuildQt -ThirdParty $third -AssimpSource out/assimp-6.0.5 -Destination out/Vexo-Qt683 -TestImages
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-Qt683/vexo.exe
```

精简版使用 OCCT 内置线程池与 Windows WIC，补充 TGA 贴图解码及单帧 GIF 调色板生成。其他编解码器支持可能与 FreeImage 存在差异。`-TestImages` 会额外编译命令行转换工具，测试普通及 RLE 压缩 TGA，并同时导出 GIF、PNG。精简包仅包含图形主程序，标准 CI 包同时包含转换工具。

此包用于本地验证。对外分发前，请核对 Qt 及第三方组件的许可条件，准备对应源码、重新链接所需材料及说明。打包脚本仅附带许可文本。

#### OCCT 体积优化

Windows 精简版默认启用 DataMin（`-CompactTables`），需要 Python 3.8 或更高版本。构建时生成紧凑的 Bernstein 表与字符转换表，保留双精度舍入差值，并合并重复编码页。每次打包前，生成的库将与原始 OCCT 实现逐项比对，结果不一致时停止构建。

如需使用原始表或未安装 Python，可在 PowerShell 中传入 `-CompactTables:$false`。直接配置 `cmake/compact-occt` 时，可通过 `-DVexo_CompactTables=OFF` 关闭。

可选的 `-OcctLto` 会在 `out/q6/occgl` 中使用 MSVC 全程序优化编译 OCCT。实测该选项可减小解压体积，但会延长链接时间并增加构建内存占用，7z 体积也可能增加。

```powershell
.\scripts\windows-local\build-compact.ps1 -ThirdParty $third -AssimpSource out/assimp-6.0.5 -OcctLto -Destination out/Vexo-OCSlim -TestImages
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-OCSlim/vexo.exe
```

#### 增量升级包

若已有上一版解压目录，可使用以下命令生成仅包含变更文件的升级包；`vexo.exe` 始终包含，包内另有更新清单与解压脚本。

```powershell
.\scripts\windows-local\new-compact-update.ps1 -Base .\out\Vexo-Windows-x64-Release
```

解压升级包后，在解压目录中运行以下命令。将路径替换为原版所在目录与新的目标目录。脚本会检查每个文件的 SHA-256，验证通过后才创建目标目录。旧目录保持不变。启动新目录中的 `vexo.exe`。

```powershell
.\expand-compact.ps1 -Base C:\Apps\Vexo-Windows-x64-Release -Destination C:\Apps\Vexo-Compact
```

## 验证

1. **手动冒烟测试**：启动 `build/Release/vexo.exe`，打开 `tests/inputs/cube.step`，确认模型、工具栏图标及中文菜单显示正常。测量立方体两个相邻面，中心距应约为 7.07 mm，最小距离为 0 mm。切换小数位并清除标注。
2. **格式回归测试**：使用 PowerShell 7、Git 及 Windows 构建，在项目根目录运行以下脚本。脚本使用仓库中的 10 个样例，首次运行时从 [Assimp v6.0.2 测试目录](https://github.com/assimp/assimp/tree/v6.0.2/test/models) 下载另外 9 个样例，并核对 Git 对象 ID。测试检查进程退出码、PNG 尺寸、前景及亮度，结果保存于 `checks/formats/`，可逐张检查几何与材质。该测试覆盖导入与缩略图渲染，不覆盖导出。

```powershell
.\scripts\windows-local\test-formats.ps1
```

3. **单元测试**：CI 在 Windows 上运行 `test-vexo.exe`，在 Linux/macOS 上运行 CTest。使用跨平台 CMake 构建并开启 `Vexo_BuildTests=ON` 后，可运行 `ctest --test-dir build --output-on-failure`。

## 项目结构

| 路径 | 内容 |
| --- | --- |
| `src/app/` | 界面与交互：主窗口、首页、标签页、命令、测量面板、文件关联 |
| `src/base/` | 文档、IO 注册、设置等核心模块 |
| `src/gui/`、`src/graphics/`、`src/qtbackend/`、`src/qtcommon/` | Qt 与 OpenCascade 的显示、渲染及适配代码 |
| `src/measure/` | 测量计算与标注 |
| `src/io_occ/` | STEP、IGES、BREP、STL、glTF、OBJ、VRML 读写 |
| `src/io_assimp/` | Assimp 支持的网格与场景格式：AMF、3DS、3MF、FBX、Collada、X3D、Blender、DirectX、ZPAC |
| `src/io_dxf/`、`src/io_ply/`、`src/io_off/`、`src/io_gmio/`、`src/io_image/` | DXF、PLY、OFF、图片等专用读写，以及可选的 gmio AMF 导出 |
| `src/io_sldprt/` | 实验性 SolidWorks 读取 |
| `src/bambu/` | 拓竹 3MF 与 ZPAC 相关处理 |
| `src/cli/` | 命令行转换器 `vexo-conv` |
| `tests/` | 单元测试与样例模型 |
| `scripts/` | 构建、格式回归、SolidWorks 验证及 Windows 安装程序（`scripts/windows-installer/`）脚本与源码 |
| `.github/` | CI、发布流程与 CI 说明 |
| `doc/` | 截图、性能记录与上游问题核查 |
| `images/`、`i18n/`、`runtime_config/`、`studio.qss`、`studio-light.qss` | 图标、翻译、运行配置与深浅主题 |
| `deps/`、`build/`、`build-ui/`、`dist/`、`checks/`、`archive/`、`out/` | 本地依赖、构建、打包、测试与归档目录，均被 Git 忽略 |

## 许可与上游

本项目保留 [BSD 2-Clause 许可原文](LICENSE.txt)。Vexo 是 [Fougue Mayo](https://github.com/fougue/mayo) 的非官方二次开发版本；第三方组件许可文本见 [3rdparty_licenses.md](doc/3rdparty_licenses.md)。
