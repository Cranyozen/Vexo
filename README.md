# Vexo

[项目主页](https://github.com/Cranyozen/Vexo) · [问题反馈](https://github.com/Cranyozen/Vexo/issues) · [构建状态](https://github.com/Cranyozen/Vexo/actions)

本项目是基于 [Fougue Mayo 0.10.0](https://github.com/fougue/mayo) 的非官方二次开发版本，采用 BSD 2-Clause 许可。支持 STEP、STL、OBJ 和 3MF，提供中文界面、模型标签页、最近文件预览与交互测量。

## 使用

从发行目录运行 `vexo.exe`。可拖入多个模型，或用 **Ctrl+O** 打开文件。分发时一起复制 `runtime/` 和 `LICENSE`。

| 操作 | 方法 |
| --- | --- |
| 调整首页缩略图大小 | Ctrl + 滚轮 |
| 切换或关闭模型 | 点击标签，点击 × 或中键关闭 |
| 展开或收起侧边栏 | Alt+0 |
| 测量 | 点击尺子，单选查看属性，按住 Shift 选择第二个元素 |
| 重新测量 | 自动模式下选择第三个新元素，或点击“清除测量” |
| 显示分量 | 勾选“在模型上显示 XYZ”，红、绿、蓝分别对应 X、Y、Z |
| 调整显示精度 | 选择 0 至 6 位小数，或跟随全局设置 |

自动模式的 XYZ 表示两个中心在各轴上的绝对距离。最大距离采用采样估算，标有 ≈。小数位数只影响显示。网格特征由三角形推断，圆弧和曲面的识别受网格密度影响。需要精确几何时优先使用 STEP。

拓竹 3MF 兼容导入用于几何预览，不还原切片、打印参数和耗材涂色。首页会调用同一程序的后台模式修复失效缩略图。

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

拓竹跨文件 3MF 转换依赖 Qt 私有 ZIP 接口。配置阶段会检查头文件与链接符号。若缺失，保留 Assimp 标准导入并输出警告。Linux 和 macOS 的实际通过情况以对应 CI 结果为准。

## Windows 本地构建

Git 和 CMake 共用项目根目录。以下命令从仓库根目录执行。脚本依赖已有的本机开发环境，单独克隆源码不包含开发包和发行运行库。

- Visual Studio 18 Community 的 MSVC x64、CMake 和 Ninja。工具路径见 [build-ui.cmd](scripts/windows-local/build-ui.cmd)。
- 根目录的 `deps/` 包含 Qt 5.15.2（msvc2019_64）、Assimp 6.0.5、OpenCascade 7.9.3 头文件和导入库。布局见构建脚本。
- 根目录的 `dist/runtime/` 需预先放好 DLL、QtPlugins 和 OpenCascade 资源。部署脚本按 DLL 清单生成 runtime.manifest。

```powershell
.\build.ps1 -BuildOnly
```

移除 `-BuildOnly` 会部署到 `dist`。若目标被占用，脚本会结束对应路径的查看器进程，请先保存工作。更改类布局或发现增量构建遗漏头文件时加 `-Clean`。日志位于 `build-ui/configure.log` 和 `build-ui/compile.log`。

## 验证

1. 启动 `dist/vexo.exe`，打开 `tests/inputs/cube.step`，确认模型、工具栏图标与中文菜单正常。
2. 测量立方体的两个相邻面，中心距应约为 7.07 mm，最小距离为 0 mm。切换小数位并清除标注。
3. 在工作区已有测试配置时，从仓库根目录运行以下命令，检查退出码为 0 且生成的 PNG 包含模型。

```powershell
$p = Start-Process .\dist\vexo.exe -ArgumentList '--thumbnail checks/integrated.ini tests/inputs/cube.step checks/results/cube.png' -Wait -PassThru
$p.ExitCode
```

## 代码导航

- `src/app/` 管理窗口、首页、标签与测量面板。后台导出入口在 `src/cli/`。
- `src/measure/` 负责测量计算与标注，`src/graphics/pickable_shape.h` 负责网格拾取。
- `src/bambu/` 处理拓竹工程。主题、图标、翻译和运行配置分别在 `studio.qss`、`images/`、`i18n/`、`runtime_config/`。

## 许可与上游

保留 [BSD 2-Clause 许可原文](LICENSE.txt)。通用构建方法和上游项目说明见 [Mayo 原始 README](README.upstream.md)。
