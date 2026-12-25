# Vexo

[项目主页](https://github.com/Cranyozen/Vexo) · [问题反馈](https://github.com/Cranyozen/Vexo/issues) · [构建状态](https://github.com/Cranyozen/Vexo/actions)

Vexo 是基于 [Fougue Mayo 0.10.0](https://github.com/fougue/mayo) 的非官方二次开发版本，采用 BSD 2-Clause 许可。提供中文界面、模型标签页、最近文件预览和交互测量。

## 使用

从发行目录运行 `vexo.exe`。可拖入多个模型，或用 **Ctrl+O** 打开文件。分发时一起复制 `runtime/` 和 `LICENSE`。

| 操作 | 方法 |
| --- | --- |
| 筛选最近文件 | Ctrl+F 搜索文件名或路径，只有一个匹配项时按回车打开 |
| 调整首页缩略图大小 | Ctrl + 滚轮，或点击 − / +，点击百分比恢复默认大小 |
| 切换或关闭模型 | 点击标签，点击 × 或中键关闭 |
| 切换视角 | 等轴视角隐藏上下左右箭头，可直接点选立方体。沿横棱点左右箭头、沿竖棱点上下箭头时，直接翻转 180° 到正对面的平行棱 |
| 反转视角 | 点击视图立方体的面、棱或角，待视角对齐后再次点击立方体中心，翻转 180° 并保持缩放 |
| 展开或收起侧边栏 | Alt+0 |
| 测量 | 点击尺子，单选查看属性，按住 Shift 选择第二个元素 |
| 重新测量 | 自动模式下选择第三个新元素，或点击“清除测量” |
| 显示分量 | 勾选“在模型上显示 XYZ”，红、绿、蓝分别对应 X、Y、Z |
| 调整显示精度 | 选择 0 至 6 位小数，或跟随全局设置 |

自动模式的 XYZ 表示两个中心在各轴上的绝对距离。最大距离采用采样估算，标有 ≈。小数位数只影响显示。网格特征由三角形推断，圆弧和曲面的识别受网格密度影响。需要精确几何时优先使用 STEP。

## 文件打开方式

打开 **选项 → 文件打开方式**，点击任意一行查看格式全名和用途。可勾选多个扩展名，或搜索后点击 **全选**、**清空** 批量调整匹配项。本页按钮独立生效，底部的 **确定** 不会提交文件关联，**取消** 也不会撤销已执行的操作。

- **设为默认打开方式** 为勾选的类型发起默认应用设置，保留其他已注册类型。Windows 会打开系统默认应用页面，请选择 Vexo 并确认对应的扩展名。
- **应用注册更改** 在 Windows 和 Linux 上注册勾选的类型、移除取消勾选的类型。此按钮也可用于刷新注册和图标。

- Windows 仅写入当前用户的注册表。移动程序后请在新位置重新勾选需要的类型。资源管理器通常在 Vexo 成为默认应用后显示对应图标，缩略图和图标缓存也会影响显示。
- Linux 使用当前用户的桌面应用目录，需安装 `desktop-file-utils` 和 `xdg-utils`。相同 MIME 类型的扩展名一起设置。
- macOS 由 Vexo.app 声明支持的格式，注册按钮可刷新 Finder 的识别结果。在“显示简介 → 打开方式”中选择 Vexo，点击“全部更改”即可设为默认。

注册后可右键单击模型，选择 **打开方式 → Vexo**。如需双击打开，请在系统中将 Vexo 设为默认应用。移除注册前，请先为这些文件选择其他默认应用。

## 大型 STEP 装配体

单独打开超大 STEP 文件且未命中缓存时，加载窗口会尝试并行显示近似三维线框。左键拖动旋转，右键平移，滚轮缩放。预览仅用于查看布局，曲线用端点连线近似，闭合曲线可能省略。完整模型就绪后再进行测量和导出。

预览适用于 512 MiB 至不足 2 GiB、带显式装配变换的部分 AP203 文件。检测到隐藏项、外部引用或不支持的结构时，程序会继续常规加载。

默认打开会读取颜色和图层。使用 OCCT 7.9 时，符合条件的 Creo 大型装配体会自动并行转换独立实体和曲面，遇到共享拓扑则回到常规转换。详见 [RMUC2026_V2.0.0.stp 完整加载实测](doc/performance.md#完整模型并行转换)。图层关联密集的复合体保留源文件的产品分组，即使开启自动展开，也不会把这些复合体拆成单独的树节点。可单独选择的零件数因此可能减少。

仅需快速检查时，可在发行目录用以下命令启动。选项对这次进程打开的所有 STEP 生效，普通启动恢复默认行为。

```powershell
.\vexo.exe --step-no-layers "$HOME\Downloads\RMUC2026_V2.0.0.stp"
.\vexo.exe --fast-step "$HOME\Downloads\RMUC2026_V2.0.0.stp"
```

`--step-no-layers` 保留零件和面的直接配色，跳过图层及其可见性规则，因此隐藏的对象可能显示。`--fast-step` 还会跳过配色。需要图层或进行保真导出时请用默认模式重新打开源文件。

各读取模式独立缓存。开启自动展开时，符合缓存条件的大型 STEP 会保存展开后的装配结构。旧缓存首次使用时会升级，之后复开可跳过展开。大型场景拖动期间可能暂时看不到投影小于 12 像素的零件，松手后恢复。详见[加载和旋转实测](doc/performance.md#大装配复开与交互)。

## 模型格式与缩略图

Windows x64 版启用 Assimp 后，以下 18 类格式的 19 个样例均已通过导入和首页缩略图渲染测试。每个样例通过同一程序的后台模式读取并输出 PNG。结果仅覆盖表中实测扩展名和样例版本，不代表完整的编辑、动画、材质或导出支持。

| 类别 | 实测格式与扩展名 |
| --- | --- |
| 工程模型 | STEP `.step`、IGES `.iges`、OpenCascade BREP `.brep`、DXF `.dxf` |
| 网格与打印 | STL `.stl`、OBJ `.obj`、PLY `.ply`、OFF `.off`、AMF `.amf`、3MF `.3mf` |
| 服装 | CLO / Marvelous Designer `.zpac`（已保存的三维三角网格、面料底色、透明度和外部 BaseColor 贴图） |
| 三维场景 | glTF `.gltf` 和 `.glb`、VRML `.wrl`、FBX `.fbx`、3DS `.3ds`、Collada `.dae`、X3D `.x3d`、DirectX `.x`、Blender `.blend` |

- 首页使用 912 × 576 深色预览。DXF 使用俯视图，其他格式默认使用等轴视图。返回首页后，程序会在后台重建旧版、损坏或源文件时间发生变化的缓存，生成成功后替换旧图。
- glTF 和 OBJ 的外部资源请保持原有相对路径。实测带贴图的 GLB 样例在预览中使用中性材质回退，未还原原始纹理。仅修改外部资源不会触发缓存刷新。
- 拓竹 3MF 兼容导入用于几何预览，不还原切片、打印参数和耗材涂色。Blender 样例来自 2.48，新版文件的兼容性取决于 Assimp。

### SOLIDWORKS 零件和装配体（实验性）

可拖入或用 Ctrl+O 打开部分 `.SLDPRT`、`.SLDASM` 文件。对 SW2022 默认配置中满足条件的单实体零件，读取器优先从 Parasolid 分区读取解析几何。当前支持由同轴完整圆边、平面、圆柱面和部分圆锥面围成的剖面。部分带直线多边形外轮廓、整圆偏心孔或盲孔的零件也可恢复为精确实体。选择圆直径或圆心工具后可直接点选圆柱面，圆心位于轴向中截面。曲面面积通过面积工具读取。

耐烧舵机样本默认恢复为 86 面闭合实体。读取器按保存的显示网格包围盒和体积筛选候选实体，只有唯一匹配时才采用。支持平面、圆柱面和部分 B 样条面上的 UV 样条裁剪。对正交圆柱的局部交线，先沿母线求交，再以样条插值并抽样检查两侧曲面残差。该交线为数值近似。可用 `node scripts/check-sw-spline.mjs build-ui/vexo-conv.exe "耐烧舵机.SLDPRT"` 验证实体与局部曲面导出。

实验性 NURBS 读取路径按齐次坐标解释正权重控制点，可处理三维边界、UV 曲线和单环曲面。跨接缝的相邻 UV 边按整周期平移。自由曲面求交仅接受能由两个不同端点唯一确定且通过残差抽查的开放分支。闭合交线、多解和无法验证的实体会回退到显示网格。新增能力通过 `scripts/check-sw-nurbs.cpp` 中的合成 XT 节点测试，仍需真实含权重的 SLDPRT 验证。独立编译该测试时需链接读取器的解压实现与 OCCT，测试已包含读取器源文件。

实验性曲面预览仅适用于能与实体平面环逐边匹配的闭合双三次放样面。在 PowerShell 设置 `$env:VEXO_SW_SPLINE_PREVIEW='1'` 后启动新的 Vexo 进程，打开耐烧舵机样本即可单独查看和测量四片曲面。此模式只导入匹配的开口面壳，导出也只包含这些面。设置为 `0` 后重新启动可恢复默认实体读取。无法验证边界时自动回退到显示网格。

其他模型通过目录定位 `Contents/DisplayLists`，校验并解压保存的显示网格，按毫米导入。装配体按缓存中的组件路径生成装配树，保留实例编号，顶点已变换到装配坐标。模型树中的复选框可以单独显示或隐藏组件。读取器尝试提取显示颜色，Qt 构建还会读取活动配置的组件颜色、隐藏及压缩标记。隐藏组件保留在树中，导出时仍可能包含这些组件。对于没有组件姿态缓存的简单装配体，Qt 构建可从组件引用表加载同目录的零件。

在 OpenCascade 7.5 及以上版本，读取器将识别到的面、实体和组件颜色及透明度写入 XCAF 材质。光泽度和金属感采用近似转换。Windows 版会尝试从 `%ProgramFiles%/SOLIDWORKS Corp/SOLIDWORKS/data/Images/shaders` 读取螺纹贴图 `diffuse/thread.png` 和铸造表面法线贴图 `surfacefinish/cast.dds`。缺少资源时仍可显示基础颜色。贴图坐标为近似值，法线效果需要支持相应材质的渲染模式。导出模型可能包含本机贴图。

显示缓存可能与当前配置不同。重复实例按零件名复用几何，同名的不同配置可能混用。未识别的面可能使用实体色或查看器默认颜色。自定义纹理、显示状态覆盖和无几何的文件夹未完整恢复。网格模式下的测量精度受离散程度限制。暂不恢复特征树、配合、任意裁剪曲面或历史分支，未支持的几何没有显示缓存时无法打开。限制为文件 512 MiB、解压缓存 256 MiB、原始条带顶点 300 万、展开后顶点 600 万。解压使用 [zlib 1.3.1 的 puff](https://github.com/madler/zlib/tree/v1.3.1/contrib/puff)，许可见 [puff.h](src/io_sldprt/puff/puff.h)。

## Windows 文件关联

双击 [register-vexo.cmd](scripts/windows-local/register-vexo.cmd) 或在项目根目录运行以下命令，将上表中的扩展名和常用别名 `.stp`、`.igs`、`.vrml` 注册到当前用户的“打开方式”。共 22 个扩展名，保留已有默认应用。移动程序后需重新注册。

```powershell
.\scripts\windows-local\file-associations.ps1
```

如需默认双击打开，可在 Windows“设置 → 应用 → 默认应用”中选择 Vexo。撤销注册可运行 `.\scripts\windows-local\file-associations.ps1 -Unregister`。缩略图显示在 Vexo 首页，脚本不安装资源管理器缩略图扩展。

## 项目结构

| 路径 | 内容 |
| --- | --- |
| src/、tests/ | C++ 源码、测试和样例模型 |
| cmake/、scripts/ | 构建工具与本地 Windows 脚本 |
| images/、i18n/、runtime_config/ | 内嵌图标、翻译和运行配置 |
| doc/、README.upstream.md | 上游文档和原始说明 |
| deps/、build-ui/ | 本地开发依赖和编译缓存 |
| dist/ | 可运行版本，含 vexo.exe、LICENSE 和 runtime/ |
| checks/、archive/ | 本地测试材料和历史归档 |

最后三行中的目录由 Git 忽略。ModelView 是本地工作区目录名，项目名称为 Vexo。

## 跨平台构建

Windows 便携版使用下方本地脚本。Linux、macOS 和常规 Windows 构建沿用上游 CMake 入口，默认使用系统 Qt 插件路径。安装 C++17 工具链、CMake、Qt、OpenCascade 和 Assimp 开发包后，在仓库根目录执行以下命令。

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DVexo_BuildTests=ON -DVexo_BuildPluginAssimp=ON
cmake --build build --config Release --parallel
```

Linux 和 macOS 单配置构建可在 build 目录执行 `./test-vexo`。无桌面的 Linux 环境需要虚拟显示服务。依赖安装和其他生成器的测试命令见 [.github/workflows](.github/workflows)。

拓竹跨文件 3MF 转换和 ZPAC 导入依赖 Qt 私有 ZIP 接口。配置阶段会检查头文件与链接符号。若缺失，保留 Assimp 标准导入并输出警告。Linux 和 macOS 的实际通过情况以对应 CI 结果为准。

ZPAC 预览已用 Marvelous Designer 8 的 PAC 数据验证。请先从 RAR 中解出 `.zpac`。文件和解压后的 PAC 各限 256 MiB。导入时将 Y 向上转为 Z 向上。暂不支持四边形裁片、重新模拟或法线、粗糙度等额外贴图。

将外部 `*_BaseColor.png` 或 `*_BaseColor.jpg` 和 ZPAC 放在同一目录。存在多张时使用以模型文件名加下划线开头的首张。默认读取裁片 baTex 和 m3LtoUV，UV 引导框无效时按 1000 × 1000 处理。若外部图集经过重新排版，可放入同名 `.uv.json` 指定每种面料的取图范围。键为从零开始的面料编号，值依次为左下角 U、V、宽、高，单位为整图的比例。每块裁片独立映射到该矩形。

## Windows 本地构建

Git 和 CMake 共用项目根目录。以下命令从仓库根目录执行。脚本依赖已有的本机开发环境，单独克隆源码不包含开发包和发行运行库。

- Visual Studio 18 Community 的 MSVC x64、CMake 和 Ninja。工具路径见 [build-ui.cmd](scripts/windows-local/build-ui.cmd)。
- 根目录的 `deps/` 包含 Qt 5.15.2（msvc2019_64）、Assimp 6.0.5、OpenCascade 7.9.3 头文件和导入库。布局见构建脚本。
- 根目录的 `dist/runtime/` 需预先放好 DLL、QtPlugins 和 OpenCascade 资源。部署脚本按 DLL 清单生成 runtime.manifest。

```powershell
.\build.ps1 -BuildOnly
```

移除 `-BuildOnly` 会部署到 `dist`。若目标被占用，脚本会结束对应路径的查看器进程，请先保存工作。更改类布局或发现增量构建遗漏头文件时加 `-Clean`。日志位于 `build-ui/configure.log` 和 `build-ui/compile.log`。

## 精简发布包

三端 Release 默认启用体积优化和编译器支持的链接时优化。可用 `-DVexo_OptimizeSize=OFF` 关闭。Linux 的 DEB 使用系统依赖和 XZ 压缩，macOS 在签名前移除本地符号。Windows CI 用对应版本的 OCCT 源码重编 TKService，保留 FreeImage 和 FreeType，关闭视频与 VR 支持。

本地完成部署后，在 Visual Studio x64 开发者 PowerShell 中运行以下命令。将 `$third` 指向包含 `freeimage-*/` 和 `freetype-*/` 的 SDK 目录，确保 `deps/occt/src`、头文件、导入库和运行库属于同一 OCCT 版本。

```powershell
cmake -S cmake/lean-service -B build-service -G Ninja -DCMAKE_BUILD_TYPE=Release `
  "-DOCCT_SOURCE=$PWD/deps/occt" "-DOCCT_INCLUDE=$PWD/deps/inc" `
  "-DOCCT_LIB=$PWD/deps/lib" "-DTHIRD_PARTY=$third"
cmake --build build-service
.\scripts\windows-local\package.ps1 -Service build-service/TKService.dll
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-Windows-x64-Release/vexo.exe
.\scripts\windows-local\archive.ps1
```

本地打包的最后一步需要 7-Zip。脚本将发布目录压缩为同级的 `Vexo-Windows-x64-Release.7z`，校验存档完整性，超过 25,000,000 字节时发出警告。可通过 `-Package` 指定其他发布目录。为避免混入旧文件，脚本不会更新已有存档。

Windows CI 在发布目录中验证程序启动和 STEP 转换，然后直接上传该目录。下载 GitHub Actions 产物后，解压一次 ZIP 即可运行。

打包脚本检查 TKService 导出符号和 DLL 依赖，保留模型自身的贴图，省去未使用的 OCCT 预设纹理和生成头文件。输出目录必须是新目录，可通过 `-Destination` 指定。缺少重编所需的 SDK 时，单独运行 `.\scripts\windows-local\package.ps1` 即可沿用原版 TKService 及其依赖。两种方式都保留原始 `dist`。

### Windows Qt 6 静态精简版

Windows 精简版和 `.github/workflows/ci_windows.yml` 使用相同的 Qt 6.8.3、OCCT 7.9.0 和 Assimp 6.0.5。CI 使用动态 Qt，精简版单独编译静态 Qt，保留桌面 OpenGL、Windows 平台、SVG 图标和 ZIP 私有接口。Qt Network、SQL、打印及部分控件已关闭。构建时脚本会检查 Qt 版本与 Windows CI 是否一致。

在 x64 Visual Studio 开发者 PowerShell 中准备 CMake、Ninja、7-Zip、Python 3.8+、原始 `dist/runtime` 和以下源码。请在仓库根目录运行。

- 将 Qt 6.8.3 的 qtbase、qtsvg 源码 ZIP 解压至 `out/q6`。首次构建加上 `-BuildQt`，默认 SDK 生成于 `out/q6/sdk`。后续可省略该开关，或用 `-StaticQt` 指定已构建的 SDK。
- 使用 Windows CI 的 OCCT SDK 和完整源码，源码提交为 `858dd02fed80c8ca68cf1d70a6e03ecf97f849ca`，默认解压至 `out/q6/OCCT-858dd02fed80c8ca68cf1d70a6e03ecf97f849ca`，可用 `-OcctSource` 覆盖。SDK 中的 `opencascade-7.9.0` 和 `3rdparty-vc14-64` 应位于同一目录。
- 将 Assimp 6.0.5 源码解压至 `out/assimp-6.0.5`。传入 `-AssimpSource` 时只编译项目使用的九个导入器，包括 ZPAC 内部的 OBJ。省略时使用 `deps/assimp-6.0.5` 的动态库。

```powershell
$third = "$PWD/OpenCASCADE-7.9.0-vc14-64/3rdparty-vc14-64"
.\scripts\windows-local\build-compact.ps1 -BuildQt -ThirdParty $third -AssimpSource out/assimp-6.0.5 -Destination out/Vexo-Qt683 -TestImages
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-Qt683/vexo.exe
```

精简版使用 OCCT 内置线程池和 Windows WIC，补充 TGA 贴图解码及单帧 GIF 调色板生成。其他编解码器支持可能与 FreeImage 有差异。`-TestImages` 会额外编译命令行转换工具，测试普通和 RLE 压缩 TGA 及同时导出 GIF、PNG。精简包只包含图形主程序，标准 CI 包同时包含转换工具。

此包用于本地验证。对外分发前请核对 Qt 和第三方组件的许可条件，准备对应源码、重新链接所需材料及说明。打包脚本仅附带许可文本。

#### OCCT 体积优化

Windows 精简版默认启用 DataMin（`-CompactTables`），需要 Python 3.8 或更高版本。构建时生成紧凑的 Bernstein 表和字符转换表，保留双精度舍入差值，合并重复编码页。每次打包前将生成的库与原始 OCCT 实现逐项比对，结果不一致时停止构建。

如需使用原始表或没有 Python，可在 PowerShell 中传入 `-CompactTables:$false`。直接配置 `cmake/compact-occt` 时可用 `-DVexo_CompactTables=OFF` 关闭。

可选的 `-OcctLto` 在 `out/q6/occgl` 中使用 MSVC 全程序优化编译 OCCT。实测该选项减小解压体积，但会延长链接时间并增加构建内存占用，7z 体积也可能增加。

```powershell
.\scripts\windows-local\build-compact.ps1 -ThirdParty $third -AssimpSource out/assimp-6.0.5 -OcctLto -Destination out/Vexo-OCSlim -TestImages
.\scripts\windows-local\test-formats.ps1 -Exe out/Vexo-OCSlim/vexo.exe
```

#### 增量升级包

如果已有上一版解压目录，可用以下命令生成只包含变更文件的升级包。

```powershell
.\scripts\windows-local\new-compact-update.ps1 -Base .\out\Vexo-Windows-x64-Release
```

解压升级包后，在解压目录运行下方命令。将路径替换为原版所在目录和新的目标目录。脚本检查每个文件的 SHA-256，验证通过后才创建目标目录。旧目录保持不变。启动新目录里的 `vexo.exe`。

```powershell
.\expand-compact.ps1 -Base C:\Apps\Vexo-Windows-x64-Release -Destination C:\Apps\Vexo-Compact
```

## 验证

1. 启动 `dist/vexo.exe`，打开 `tests/inputs/cube.step`，确认模型、工具栏图标与中文菜单正常。
2. 测量立方体的两个相邻面，中心距应约为 7.07 mm，最小距离为 0 mm。切换小数位并清除标注。
3. 使用 PowerShell 7 和 Git，在项目根目录运行下方回归测试。脚本使用仓库中的 10 个样例，首次运行时从 [Assimp v6.0.2 测试目录](https://github.com/assimp/assimp/tree/v6.0.2/test/models) 下载另外 9 个样例并核对 Git 对象 ID。测试检查进程退出码、PNG 尺寸、前景和亮度。结果位于 `checks/formats/`，可逐张检查几何和材质。

```powershell
.\scripts\windows-local\test-formats.ps1
```

## 代码导航

- `src/app/` 管理窗口、首页、标签与测量面板。后台导出入口在 `src/cli/`。
- `src/measure/` 负责测量计算与标注，`src/graphics/pickable_shape.h` 负责网格拾取。
- `src/bambu/` 处理拓竹工程。主题、图标、翻译和运行配置分别在 `studio.qss`、`images/`、`i18n/`、`runtime_config/`。

## 许可与上游

保留 [BSD 2-Clause 许可原文](LICENSE.txt)。通用构建方法和上游项目说明见 [Mayo 原始 README](README.upstream.md)。
