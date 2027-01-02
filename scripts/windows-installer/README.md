# Windows 安装程序（7-Zip 自解压）

本目录实现 `Vexo-<版本>-Windows-x64-Release-Installer.exe`（CI 上传名在版本后附加 7 位提交哈希 `<hash>`；发布资产不含哈希）。安装程序是一个自解压可执行文件：UI 与安装逻辑为原生 Win32，实际程序文件存放在附加的 7z 归档中，由内嵌的 7-Zip 精简解压器 `7zr.exe` 直接释放到用户选择的安装目录。

## 结构

| 路径 | 作用 |
| --- | --- |
| `build.ps1` | 打包入口：编译/复用安装向导与卸载程序，生成 payload 与 7z 归档，并把归档附加到安装向导末尾 |
| `build-setup.ps1` | 编译 `setup.exe`（内嵌 `7zr.exe` 与 LICENSE 资源）和轻量 `uninstall.exe`（同一套 C++ 源码，不同资源） |
| `fetch-7zr.ps1` | 下载固定版本的官方 7-Zip 26.06 `7zr.exe` 并按 SHA-256 校验，缓存于 `out/cache/` |
| `test-installer.ps1` | 端到端测试：静默安装、注册表、快捷方式、启动/转换、覆盖升级、静默卸载与清理 |
| `setup/` | 安装向导 C++ 源码、清单与版本资源模板 |
| `common.ps1` | 版本读取、7z / Visual Studio 工具定位、构建目录清理等公用函数 |
| `THIRD-PARTY-NOTICES.txt`、`7zip-license.txt` | 随安装包分发的 7-Zip 说明与许可全文 |

## 单文件自解压结构

最终 exe = 安装向导 `setup.exe` + 直接附加在末尾的 7z 归档：

- 启动安装程序时只有原生向导会打开，**没有前置的 7z 解压过程或临时目录解压窗口**。
- 7z 归档根目录就是实际程序文件：`vexo.exe`、`vexo-conv.exe`、运行库、Qt 插件、`uninstall.exe`、`LICENSE.txt`、许可说明等。
- `setup.exe` 内嵌了三种资源：应用图标/清单/版本信息、`LICENSE.txt`（用于向导中的许可协议链接）、`7zr.exe`（600 KB 的 7-Zip Reduced Standalone Console，26.06 版本）。
- 点击“安装”后，向导把内嵌 `7zr.exe` 释放到 `%TEMP%\vexo-7zr-*.exe`，执行 `7zr x <安装程序自身> -o<同卷暂存目录>`，将实际程序文件直接释放到 `<目标父目录>/.vexo-staging-*`；随后校验 `vexo.exe`/`uninstall.exe` 存在、写入 `install-manifest.txt`，再用同卷目录重命名原子替换到最终安装目录（旧目录先改名为 `.vexo-backup-*`，成功后删除；失败则回滚）。安装完成后临时 `7zr.exe` 立即删除。
- 安装后的 `%LOCALAPPDATA%\Programs\Vexo\vexo.exe` 是普通程序目录中的真实文件；运行应用时不会再自解压。安装目录中的 `uninstall.exe` 不包含 7z 归档（约 430 KB），不是完整安装包。

`build-setup.ps1` 的编译产物：

- `out/tools/setup.exe`：安装向导 + `LICENSE.txt` 资源（ID 100）+ `7zr.exe` 资源（ID 101）。
- `out/tools/uninstall.exe`：同一 C++ 代码与版本资源，但不含许可/7zr 资源，供 `build.ps1` 放进归档。

界面行为：

- 安装/卸载过程中不再弹出独立窗口。进度/完成页左下角显示“查看详细信息”按钮（`View details` / `Voir les détails`），点击后在同一主窗口内切换到详情页，用只读多行文本框实时追加带时间戳的步骤日志，底部“返回”按钮（`Back` / `Retour`）回到之前的进度或完成页；安装/卸载完成时会自动从详情页切回结果页。详细步骤同时通过 `LogLine` 写入 `/LOG=<文件>` 日志。
- 多语言：界面支持简体中文、English、Français。默认读取 Windows 显示语言；安装向导主界面右下角有语言下拉框，空闲时可即时切换全部文案、按钮、提示、错误信息与后续步骤日志语言；安装时会把语言代码写入卸载注册表项（`Language`），卸载向导默认沿用该语言（没有记录时跟随系统语言）。`/LANG=zh|en|fr` 可强制指定语言，卸载程序重启动时会自动携带同一语言。核心日志消息与用户可见错误通过 `Loc(zh, en, fr)` 统一选择。

`fetch-7zr.ps1` 固定下载 `https://github.com/ip7z/7zip/releases/download/26.06/7zr.exe`，SHA-256 为 `E80DB2DAD715A6C5ADABE292D31ED54E11F4E9B99CA349827B50573B175891BC`。

## 安装行为

- 默认安装目录：`%LOCALAPPDATA%\Programs\Vexo`；所有注册项与快捷方式面向当前用户（`HKCU`、桌面、当前用户开始菜单），无需管理员权限。交互向导支持修改安装位置（“浏览...”文件夹选择框），以及桌面快捷方式、开始菜单快捷方式和文件关联选项。
- 文件打开方式：注册 23 个常用扩展名，ProgID `Vexo.Model`，写入 `OpenWithProgids` 与 `Software\Vexo\Capabilities`，不强行修改系统默认应用。
- 资源管理器预览组件 `vexo-preview.dll` 随应用安装。用户在“选项 → 文件打开方式”中单独启用，安装向导的关联选项不影响预览。卸载时仅清理由当前安装目录提供的缩略图及预览窗格注册。选择删除个人数据还会清理 Vexo 保存的预览缓存。
- 升级：静默模式或交互向导检测到已有安装时沿用注册的安装位置，直接释放新版本到暂存目录后原子替换；快捷方式与关联按当前选项重建/更新或移除。
- 卸载：`uninstall.exe` 先复制到 `%TEMP%\VexoUninstall-*.exe` 再重新启动，避免锁定安装目录中的原文件。卸载会先尝试关闭该目录下运行的 `vexo.exe`/`vexo-conv.exe`（交互模式询问，静默模式直接结束），按清单删除文件与空目录，清理本安装拥有的快捷方式、文件关联（含应用注册的 `Vexo.Model.<扩展名>` ProgID）与卸载条目，并删除临时副本。`/PURGEDATA` 额外清理 `%LOCALAPPDATA%\Vexo\Vexo`、`%APPDATA%\Vexo\Vexo` 与 `HKCU\Software\Vexo\Vexo`。
- 升级会保留旧清单以外的文件，遇到路径冲突会中止。已有非空安装目录缺少有效清单时，升级和卸载均会停止。请先恢复清单，或备份个人文件后手动清理。
- 被占用的文件会通过 `MOVEFILE_DELAY_UNTIL_REBOOT` 安排重启后删除，并在卸载完成页提示；无法安排的删除错误会保留清单与卸载条目，便于重试。

交互安装遇到错误时可重试或取消。桌面快捷方式、开始菜单快捷方式和文件关联可分别跳过，完成时会列出跳过的步骤。安装目录、解压、文件校验和卸载注册是必需步骤。文件替换前的失败会重新开始安装，注册阶段可原地重试。取消会触发清理或回滚。静默模式不弹窗，失败时返回非零退出码。

静默开关与示例见仓库根目录 `README.md`。未识别参数返回非零退出码；静默模式下错误写入 `/LOG=<文件>` 指定的 UTF-8 日志（如提供）。

## 本地构建与测试

```powershell
.\scripts\windows-installer\build.ps1 -Source out\Vexo-Windows-x64-Release
.\scripts\windows-installer\test-installer.ps1
```

需要 x64 Visual Studio C++ 生成工具（`vswhere` 可定位）、7-Zip（用于压缩归档，运行时用户机器不需要），以及首次构建时的网络访问（下载 `7zr.exe`）。`build.ps1` 的常用参数：

- `-OutputDir <目录>`：安装程序输出目录，默认 `out/installer`。
- `-Version <x.y.z>`：覆盖从 `CMakeLists.txt` 读取的版本号。
- `-SetupExe <文件>`、`-UninstallExe <文件>`：复用已编译的安装向导与卸载程序，跳过编译步骤（`-UninstallExe` 默认取 `-SetupExe` 同目录的 `uninstall.exe`）。
- `-Force`：忽略缓存并重新编译向导与卸载程序。
- `-KeepWork`：保留 `out/installer-build/` 便于排查。

`test-installer.ps1` 需要当前用户没有已有的 Vexo 注册信息（`HKCU\Software\Microsoft\Windows\CurrentVersion\Uninstall\Vexo`、`Software\Vexo`、`Software\Classes\Vexo.Model`）和快捷方式；发现已有安装会直接报错，避免覆盖真实环境。测试会创建唯一临时目录，并在结束时清理。

若本机安全软件拦截安装器写入桌面快捷方式或 `shell\open\command`（测试会在对应步骤失败并保留日志），可在本地调试时临时加入：

```powershell
.\scripts\windows-installer\test-installer.ps1 -SkipDesktopShortcut -SkipAssociations
```

这两个开关仅用于排除本机环境干扰；CI 与发布前验证应运行默认的完整测试。
