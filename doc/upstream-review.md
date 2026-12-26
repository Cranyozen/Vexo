# Mayo 开放问题核查

2026-12-23 获取 [GitHub 开放记录](https://github.com/fougue/mayo/issues?q=is%3Aopen)，共 72 条 issue 和 8 个 PR。基于 Vexo 2760131 核对。范围限开放记录，未逐条复现，也未更改上游状态。

验证环境为 Windows x64、MSVC、Qt 5.15.2 和 OCCT 7.9.3。全量 Release 构建后，test-vexo 通过 231 项，失败和跳过均为 0。窗口交互、网络目录性能及 Linux 行为未经实机验证。STL 重新划分使用几何副本，大模型会额外占用内存。

图形修复和测试改编自 [mingisrookie 的 PR 431](https://github.com/fougue/mayo/pull/431)，保留源文件版权及 BSD-2-Clause 许可。

| 编号 | 上游标题 | 本地处理 |
|---|---|---|
| [PR441](https://github.com/fougue/mayo/pull/441) | App: delay showing and closing DialogTaskManager for short tasks | 已改。短任务延迟显示，连续任务共用窗口，最后一个任务结束后再关闭。需在 Mutter 下复测。 |
| [PR440](https://github.com/fougue/mayo/pull/440) | App: avoid X11 keyboard grab on xcb in WidgetOccViewController | 已改。xcb 视口使用 Qt 焦点，不再独占键盘。需在 X11 下验证。 |
| [PR439](https://github.com/fougue/mayo/pull/439) | App: add 3D mouse(SpaceMouse) navigation on Windows | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#438](https://github.com/fougue/mayo/issues/438) | STEP material density shown as 7.85 kg/m³ instead of 7850 kg/m³ | 已测。OCCT 7.9 系列在 STEP 转换时处理 SI 质量前缀。克和千克样例均为 7850 kg/m³。 |
| [PR437](https://github.com/fougue/mayo/pull/437) | Add visibility controls and model-tree selection tools | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#436](https://github.com/fougue/mayo/issues/436) | Add visibility controls and model-tree selection tools | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#435](https://github.com/fougue/mayo/issues/435) | Open file will fill recent filename | 已改。打开和保存均只记目录，兼容历史文件路径，取消单选不再写入空路径。 |
| [PR433](https://github.com/fougue/mayo/pull/433) | App: add user-configurable keyboard shortcuts and view commands | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [PR431](https://github.com/fougue/mayo/pull/431) | Fix long isolines and fit-all bounds for unbounded STEP faces | 已移植并测试。保留 Vexo 的网格拾取逻辑，隐藏无边界、无有效网格且参数域无限的面。原始几何仍可导出。 |
| [PR430](https://github.com/fougue/mayo/pull/430) | Touch & usability fixes | 部分处理。隐藏文件面板时推迟目录扫描。DXF 的 CRLF 处理本地已有。可见面板仍同步读目录，触控等功能未移植。 |
| [#429](https://github.com/fougue/mayo/issues/429) | Color from parent | 待用原模型核对导入器、几何和显示差异。 |
| [#427](https://github.com/fougue/mayo/issues/427) | Persist camera projection (perspective/orthographic) as a graphics setting | 已改。切换投影会保存默认值，新文档使用该设置。 |
| [#425](https://github.com/fougue/mayo/issues/425) | HiDPI issue (perhaps related to Wayland?) on AppImage v0.10.0 | 待在对应 Linux 显示栈、驱动或缩放环境复现。 |
| [#423](https://github.com/fougue/mayo/issues/423) | Measure overall bounding box of an assembly | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#422](https://github.com/fougue/mayo/issues/422) | Warning on glb open | 需原始 GLB 判断警告对应的内容是否丢失。 |
| [#421](https://github.com/fougue/mayo/issues/421) | Is it possible to add the ability to measure fillets? | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#420](https://github.com/fougue/mayo/issues/420) | Add a setting option: | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#419](https://github.com/fougue/mayo/issues/419) | Keyboard input is captured and OS global shortcuts fail when mouse is over 3D window | 同 #440。 |
| [#416](https://github.com/fougue/mayo/issues/416) | AppImage: Remove `libfuse2` dependency | 打包、发布或 CI 请求，未改发布流程。 |
| [#415](https://github.com/fougue/mayo/issues/415) | Linux: Embed AppImage update information | 打包、发布或 CI 请求，未改发布流程。 |
| [#399](https://github.com/fougue/mayo/issues/399) | I hope there will be an Android version | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#398](https://github.com/fougue/mayo/issues/398) | GLB Export options for mat4/compact/trs does not produce different files | 已测。glTF JSON 中的矩阵、TRS 和 UV 属性随选项变化。 |
| [#389](https://github.com/fougue/mayo/issues/389) | Basic modifications - origin shift, axis rotation, color | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#388](https://github.com/fougue/mayo/issues/388) | Export Visible Items | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [PR384](https://github.com/fougue/mayo/pull/384) | feat: add runtime theme switching via Window menu (issue #339) | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#382](https://github.com/fougue/mayo/issues/382) | Make zoom hotkeys configurable | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#365](https://github.com/fougue/mayo/issues/365) | Packaging convenience | 打包、发布或 CI 请求，未改发布流程。 |
| [#364](https://github.com/fougue/mayo/issues/364) | Cannot export an .STL file to .STEP - exported file is empty (possible bug?) | 防护已测。默认 STEP 导出拒绝仅有网格的面。未实现反向重建曲面，AP242 保留原行为。 |
| [#356](https://github.com/fougue/mayo/issues/356) | Support for Parasolid .x_t files | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#354](https://github.com/fougue/mayo/issues/354) | Importing Large .stp Files causes to stop Mayo | 需要大文件样本和内存、耗时记录。 |
| [#353](https://github.com/fougue/mayo/issues/353) | the Task cannot be closed when exporting | 部分处理。移除独立任务计数器，按任务 ID 管理窗口，导出前复制选区。原 Linux 挂起未复现。 |
| [#348](https://github.com/fougue/mayo/issues/348) | about the clipplane | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#343](https://github.com/fougue/mayo/issues/343) | mayo-conv.exe crashes with Access Violation (0xC0000005) when converting specific STL to IGS on Windows | 防护已测。IGES 导出前拒绝无支撑曲面的面。原始崩溃样本未验证。 |
| [#339](https://github.com/fougue/mayo/issues/339) | Query: light mode | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#337](https://github.com/fougue/mayo/issues/337) | In "inspect XDE", entries are not displayed correctly after a hot reload | 未复现。检查器直接读取 TDF 标签路径，需区分真实标签序号变化与过期显示。 |
| [#336](https://github.com/fougue/mayo/issues/336) | both v0.9.0 and master segfault | 待在对应 Linux 显示栈、驱动或缩放环境复现。 |
| [#333](https://github.com/fougue/mayo/issues/333) | Exported bodies are bigger in size than the original file | 需比较相同导出模式下的实体和元数据。文件体积变化本身不能证明重复导出。 |
| [#331](https://github.com/fougue/mayo/issues/331) | Add search for model tree | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#330](https://github.com/fougue/mayo/issues/330) | XIO:  fatal IO error 62 (Timer expired) on X server ":0" | 待在对应 Linux 显示栈、驱动或缩放环境复现。 |
| [#329](https://github.com/fougue/mayo/issues/329) | Missing colors and names when reading IGES files | 待用原模型核对导入器、几何和显示差异。 |
| [#325](https://github.com/fougue/mayo/issues/325) | Measuring should work with cursor as main tool | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#323](https://github.com/fougue/mayo/issues/323) | Crash on NVIDIA / hyprland | 待在对应 Linux 显示栈、驱动或缩放环境复现。 |
| [#319](https://github.com/fougue/mayo/issues/319) | Auto Convert STEP to STEP 242 and store Shape Representation | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#317](https://github.com/fougue/mayo/issues/317) | IGES import freeze on incmesh | 需要可复现的 IGES 样本和网格线程调用栈。 |
| [#314](https://github.com/fougue/mayo/issues/314) | Upload CI builds as artifacts to Github actions | 打包、发布或 CI 请求，未改发布流程。 |
| [#303](https://github.com/fougue/mayo/issues/303) | Error with Step File | 待用原模型核对导入器、几何和显示差异。 |
| [#295](https://github.com/fougue/mayo/issues/295) | Support for measuring perpendicular to a plane | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#294](https://github.com/fougue/mayo/issues/294) | Please create a Preview Handler for Microsoft Explorer | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#293](https://github.com/fougue/mayo/issues/293) | zoom to mouse position or to selected bodies | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#291](https://github.com/fougue/mayo/issues/291) | Pick a point and set as rotation center. | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#289](https://github.com/fougue/mayo/issues/289) | Export to image using active camera orientation and transparent background | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#282](https://github.com/fougue/mayo/issues/282) | some model types in dxf data cannot be read | 待用原模型核对导入器、几何和显示差异。 |
| [#281](https://github.com/fougue/mayo/issues/281) | QOpenGLWidget displays black screen | 待在对应 Linux 显示栈、驱动或缩放环境复现。 |
| [#280](https://github.com/fougue/mayo/issues/280) | FCStd file support | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#262](https://github.com/fougue/mayo/issues/262) | Export each part as separate STL and STEP file from console | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#248](https://github.com/fougue/mayo/issues/248) | Export to formats supported by Assimp library | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#247](https://github.com/fougue/mayo/issues/247) | Support model animations | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#245](https://github.com/fougue/mayo/issues/245) | Incorrectly displayed 3mf file | 待用原模型核对导入器、几何和显示差异。 |
| [#236](https://github.com/fougue/mayo/issues/236) | Simple mockup ability | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#235](https://github.com/fougue/mayo/issues/235) | Support for JT format | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#234](https://github.com/fougue/mayo/issues/234) | Custom background colors in the viewport | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#232](https://github.com/fougue/mayo/issues/232) | about integrate mayo TO WPF | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#220](https://github.com/fougue/mayo/issues/220) | wasm reply | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#208](https://github.com/fougue/mayo/issues/208) | Intelligent tesselation settings | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#207](https://github.com/fougue/mayo/issues/207) | USD export format support | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#206](https://github.com/fougue/mayo/issues/206) | Export everything | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#163](https://github.com/fougue/mayo/issues/163) | Support reading of DWG files | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#156](https://github.com/fougue/mayo/issues/156) | Add to package managers like scoop, winget and chocolatey | 打包、发布或 CI 请求，未改发布流程。 |
| [#141](https://github.com/fougue/mayo/issues/141) | Marking of Geometric tolerance | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#137](https://github.com/fougue/mayo/issues/137) | BRep meshing settings change KO | 已测。STL 导出在副本上使用当前精度重新划分几何面，保留视图网格。 |
| [#134](https://github.com/fougue/mayo/issues/134) | Support 3DXML format for export | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#131](https://github.com/fougue/mayo/issues/131) | Add view rotation controls | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#130](https://github.com/fougue/mayo/issues/130) | Adapt scale of clip plane capping texture | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#124](https://github.com/fougue/mayo/issues/124) | Geometry shapes quality check | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#121](https://github.com/fougue/mayo/issues/121) | Surface Selection in Mayo | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#108](https://github.com/fougue/mayo/issues/108) | Support Point Cloud E57 format | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#89](https://github.com/fougue/mayo/issues/89) | glTF,OBJ: Support header meta-data | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#71](https://github.com/fougue/mayo/issues/71) | Support IFC file format | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#49](https://github.com/fougue/mayo/issues/49) | Color by surface | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
| [#28](https://github.com/fougue/mayo/issues/28) | Rhino importer | 功能、平台扩展或使用咨询，未纳入本次缺陷修复。 |
