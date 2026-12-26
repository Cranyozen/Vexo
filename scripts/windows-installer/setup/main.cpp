#include "common.h"

#include "install.h"
#include "registry.h"
#include "ui.h"
#include "util.h"

#include <cstdio>
#include <cwchar>
#include <vector>

namespace {

using namespace vexo;

struct ParsedArgs {
    bool silent = false;
    bool help = false;
    bool uninstall = false;
    bool fromTemp = false;
    bool noDesktop = false;
    bool noStartMenu = false;
    bool noAssociations = false;
    bool noLaunch = false;
    bool run = false;
    bool purgeData = false;
    bool hasInstallDir = false;
    std::wstring installDir;
    std::wstring logPath;
    std::wstring language;
    bool hasLanguage = false;
    std::wstring error;
};

bool ParseArgs(ParsedArgs& options)
{
    int argc = 0;
    LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
    if (!argv) {
        options.error = Loc(L"无法解析命令行。", L"Could not parse the command line.",
                            L"Impossible d'analyser la ligne de commande.");
        return false;
    }
    auto fail = [&](const std::wstring& text) {
        options.error = text;
        LocalFree(argv);
        return false;
    };

    auto isSilentToken = [](const std::wstring& token) {
        return EqualsNoCase(token, L"/S") || EqualsNoCase(token, L"/SILENT") ||
               EqualsNoCase(token, L"-S") || EqualsNoCase(token, L"-SILENT") ||
               EqualsNoCase(token, L"--SILENT") || EqualsNoCase(token, L"/VERYSILENT");
    };
    // Remember silent mode even if a later argument is invalid, so error
    // reporting never opens a blocking message box in unattended runs.
    for (int i = 1; i < argc; ++i) {
        if (isSilentToken(argv[i]))
            options.silent = true;
    }

    for (int i = 1; i < argc; ++i) {
        std::wstring arg = argv[i];
        if (arg.empty() || arg == L"-y")
            continue;
        if (EqualsNoCase(arg, L"/?") || EqualsNoCase(arg, L"/help") || EqualsNoCase(arg, L"-h") ||
            EqualsNoCase(arg, L"--help")) {
            options.help = true;
            continue;
        }
        if (isSilentToken(arg)) {
            options.silent = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/NODESKTOP") || EqualsNoCase(arg, L"/NODESK")) {
            options.noDesktop = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/NOSTARTMENU") || EqualsNoCase(arg, L"/NOSTART")) {
            options.noStartMenu = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/NOASSOCIATIONS") || EqualsNoCase(arg, L"/NOASSOC") ||
            EqualsNoCase(arg, L"/NOREGISTER")) {
            options.noAssociations = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/NOLAUNCH")) {
            options.noLaunch = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/RUN")) {
            options.run = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/PURGEDATA")) {
            options.purgeData = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/UNINSTALL")) {
            options.uninstall = true;
            continue;
        }
        if (EqualsNoCase(arg, L"/FROMTEMP")) {
            options.fromTemp = true;
            continue;
        }

        std::wstring value;
        bool isDirArg = false;
        for (const wchar_t* prefix : {L"/D=", L"/DIR=", L"/DIRECTORY=", L"/INSTALLDIR="}) {
            if (StartsWithNoCase(arg, prefix)) {
                value = arg.substr(wcslen(prefix));
                isDirArg = true;
                break;
            }
        }
        if (isDirArg) {
            if (value.empty()) {
                if (i + 1 >= argc)
                    return fail(std::wstring(Loc(L"参数缺少路径：", L"Missing path for option: ",
                                                L"Chemin manquant pour l'option : ")) + arg);
                value = argv[++i];
            }
            if (value.empty())
                return fail(Loc(L"安装路径不能为空。", L"The install path cannot be empty.",
                                L"Le chemin d'installation ne peut pas être vide."));
            options.hasInstallDir = true;
            options.installDir = value;
            continue;
        }
        if (EqualsNoCase(arg, L"/D") || EqualsNoCase(arg, L"/DIR") || EqualsNoCase(arg, L"/DIRECTORY")) {
            if (i + 1 >= argc)
                return fail(std::wstring(Loc(L"参数缺少路径：", L"Missing path for option: ",
                                            L"Chemin manquant pour l'option : ")) + arg);
            const std::wstring next = argv[++i];
            if (next.empty())
                return fail(Loc(L"安装路径不能为空。", L"The install path cannot be empty.",
                                L"Le chemin d'installation ne peut pas être vide."));
            options.hasInstallDir = true;
            options.installDir = next;
            continue;
        }
        if (StartsWithNoCase(arg, L"/LOG=")) {
            value = arg.substr(5);
            if (value.empty()) {
                if (i + 1 >= argc)
                    return fail(Loc(L"参数 /LOG= 缺少日志文件路径。", L"Option /LOG= requires a log file path.",
                                    L"L'option /LOG= nécessite un chemin de fichier journal."));
                value = argv[++i];
            }
            options.logPath = value;
            continue;
        }
        if (StartsWithNoCase(arg, L"/LANG=")) {
            value = arg.substr(6);
            if (value.empty()) {
                if (i + 1 >= argc)
                    return fail(Loc(L"参数 /LANG= 缺少语言代码（zh、en 或 fr）。",
                                    L"Option /LANG= requires a language code (zh, en or fr).",
                                    L"L'option /LANG= nécessite un code de langue (zh, en ou fr)."));
                value = argv[++i];
            }
            options.hasLanguage = true;
            options.language = value;
            continue;
        }
        if (EqualsNoCase(arg, L"/LANG")) {
            if (i + 1 >= argc)
                return fail(Loc(L"参数 /LANG 缺少语言代码（zh、en 或 fr）。",
                                L"Option /LANG requires a language code (zh, en or fr).",
                                L"L'option /LANG nécessite un code de langue (zh, en ou fr)."));
            options.hasLanguage = true;
            options.language = argv[++i];
            continue;
        }
        return fail(std::wstring(Loc(L"未知参数：", L"Unknown option: ", L"Option inconnue : ")) + arg);
    }
    LocalFree(argv);
    return true;
}

void WriteConsoleLine(const std::wstring& text)
{
    if (!AttachConsole(ATTACH_PARENT_PROCESS))
        return;
    HANDLE handle = GetStdHandle(STD_ERROR_HANDLE);
    if (handle && handle != INVALID_HANDLE_VALUE) {
        const std::wstring line = text + L"\r\n";
        const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
                                              nullptr, 0, nullptr, nullptr);
        if (bytes > 0) {
            std::string utf8(static_cast<size_t>(bytes), '\0');
            WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
                                utf8.data(), bytes, nullptr, nullptr);
            DWORD written = 0;
            WriteFile(handle, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        }
    }
    FreeConsole();
}

void ShowMessage(const std::wstring& text, UINT icon, bool silent)
{
    if (silent) {
        LogLine(text);
        WriteConsoleLine(text);
        return;
    }
    MessageBoxW(nullptr, text.c_str(), L"Vexo", MB_OK | icon);
}

void ShowUsage()
{
    const wchar_t* body = Loc(
        L"用法：\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe [选项]\n"
        L"  uninstall.exe [选项]\n\n"
        L"安装选项：\n"
        L"  /S, /silent              静默安装，不显示窗口\n"
        L"  /D=<路径>                指定安装目录（也可使用 /DIR=<路径>）\n"
        L"  /NODESKTOP               不创建桌面快捷方式\n"
        L"  /NOSTARTMENU             不创建开始菜单快捷方式\n"
        L"  /NOASSOCIATIONS          不注册文件打开方式\n"
        L"  /NOLAUNCH                交互安装完成后不默认勾选“立即运行 Vexo”\n"
        L"  /RUN                     静默安装完成后运行 Vexo\n"
        L"  /LANG=<zh|en|fr>         指定界面语言（默认跟随系统）\n"
        L"  /LOG=<文件>              将详细安装日志写入指定文件\n\n"
        L"卸载选项：\n"
        L"  /S, /silent              静默卸载\n"
        L"  /PURGEDATA               同时删除个人设置、缓存与最近文件记录\n"
        L"  /LANG=<zh|en|fr>         指定界面语言\n"
        L"  /LOG=<文件>              将详细卸载日志写入指定文件\n\n"
        L"示例：\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe /S /D=\"C:\\Users\\me\\Apps\\Vexo\"\n"
        L"  \"C:\\Users\\me\\AppData\\Local\\Programs\\Vexo\\uninstall.exe\" /S",
        L"Usage:\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe [options]\n"
        L"  uninstall.exe [options]\n\n"
        L"Install options:\n"
        L"  /S, /silent              Silent install without windows\n"
        L"  /D=<path>                Set the installation folder (alias: /DIR=<path>)\n"
        L"  /NODESKTOP               Do not create a desktop shortcut\n"
        L"  /NOSTARTMENU             Do not create Start Menu shortcuts\n"
        L"  /NOASSOCIATIONS          Do not register file associations\n"
        L"  /NOLAUNCH                Do not preselect \"Launch Vexo now\" in the wizard\n"
        L"  /RUN                     Launch Vexo after a silent install\n"
        L"  /LANG=<zh|en|fr>         Set the interface language (defaults to Windows)\n"
        L"  /LOG=<file>              Append detailed install logs to a file\n\n"
        L"Uninstall options:\n"
        L"  /S, /silent              Silent uninstall\n"
        L"  /PURGEDATA               Also delete settings, caches and recent-file history\n"
        L"  /LANG=<zh|en|fr>         Set the interface language\n"
        L"  /LOG=<file>              Append detailed uninstall logs to a file\n\n"
        L"Examples:\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe /S /D=\"C:\\Users\\me\\Apps\\Vexo\"\n"
        L"  \"C:\\Users\\me\\AppData\\Local\\Programs\\Vexo\\uninstall.exe\" /S",
        L"Utilisation :\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe [options]\n"
        L"  uninstall.exe [options]\n\n"
        L"Options d'installation :\n"
        L"  /S, /silent              Installation silencieuse sans fenêtre\n"
        L"  /D=<chemin>              Dossier d'installation (alias : /DIR=<chemin>)\n"
        L"  /NODESKTOP               Ne pas créer de raccourci sur le Bureau\n"
        L"  /NOSTARTMENU             Ne pas créer de raccourcis dans le menu Démarrer\n"
        L"  /NOASSOCIATIONS          Ne pas enregistrer les associations de fichiers\n"
        L"  /NOLAUNCH                Ne pas cocher « Lancer Vexo maintenant » dans l'assistant\n"
        L"  /RUN                     Lancer Vexo après une installation silencieuse\n"
        L"  /LANG=<zh|en|fr>         Choisir la langue de l'interface (par défaut : Windows)\n"
        L"  /LOG=<fichier>           Ajouter le journal détaillé de l'installation à un fichier\n\n"
        L"Options de désinstallation :\n"
        L"  /S, /silent              Désinstallation silencieuse\n"
        L"  /PURGEDATA               Supprimer aussi les paramètres, caches et fichiers récents\n"
        L"  /LANG=<zh|en|fr>         Choisir la langue de l'interface\n"
        L"  /LOG=<fichier>           Ajouter le journal détaillé de la désinstallation à un fichier\n\n"
        L"Exemples :\n"
        L"  Vexo-<version>-Windows-x64-Release-Installer.exe /S /D=\"C:\\Users\\me\\Apps\\Vexo\"\n"
        L"  \"C:\\Users\\me\\AppData\\Local\\Programs\\Vexo\\uninstall.exe\" /S");
    const std::wstring title = std::wstring(Loc(L"Vexo 安装程序", L"Vexo Setup",
                                                 L"Programme d'installation de Vexo")) + L" " + kVersion;
    const std::wstring text = title + L"\n\n" + body;
    MessageBoxW(nullptr, text.c_str(), title.c_str(), MB_OK | MB_ICONINFORMATION);
}

bool ResolveInstallDir(const ParsedArgs& args, std::wstring& dir, std::wstring& error,
                       std::wstring* previousVersion = nullptr)
{
    const InstallInfo info = ReadInstallInfo();
    if (previousVersion)
        *previousVersion = info.displayVersion;
    std::wstring raw;
    if (args.hasInstallDir) {
        raw = args.installDir;
    } else if (!info.installLocation.empty()) {
        raw = info.installLocation;
    } else {
        raw = DefaultInstallDir();
    }
    if (!NormalizeInstallPath(raw, dir, error)) {
        if (!args.hasInstallDir) {
            if (!NormalizeInstallPath(DefaultInstallDir(), dir, error))
                return false;
            return true;
        }
        return false;
    }
    return true;
}

bool IsUninstallerExecutable(const std::wstring& modulePath)
{
    const wchar_t* name = PathFindFileNameW(modulePath.c_str());
    return name && _wcsicmp(name, kUninstallExe) == 0;
}

bool RelaunchUninstallerFromTemp(const std::wstring& modulePath, const std::wstring& installDir,
                                 const ParsedArgs& args, std::wstring& error)
{
    error.clear();
    const std::wstring tempDir = GetTempDir();
    if (tempDir.empty()) {
        error = Loc(L"无法定位临时文件夹。", L"Could not locate the temporary folder.",
                    L"Impossible de localiser le dossier temporaire.");
        return false;
    }
    const std::wstring tempExe = JoinPath(tempDir, L"VexoUninstall-" +
                                                      std::to_wstring(GetCurrentProcessId()) + L"-" +
                                                      std::to_wstring(GetTickCount64()) + L".exe");
    if (!CopyFileW(modulePath.c_str(), tempExe.c_str(), FALSE)) {
        error = std::wstring(Loc(L"无法复制卸载程序到临时文件夹：",
                                 L"Could not copy the uninstaller to the temporary folder: ",
                                 L"Impossible de copier le désinstalleur dans le dossier temporaire : ")) +
                FormatWin32Error(GetLastError());
        return false;
    }
    std::wstring command = QuoteArg(tempExe) + L" /uninstall /fromtemp " +
                           QuoteArg(L"/D=" + installDir);
    if (args.silent)
        command += L" /S";
    if (args.purgeData)
        command += L" /PURGEDATA";
    command += L" " + QuoteArg(L"/LANG=" + std::wstring(LanguageCode(GetLanguage())));
    if (!args.logPath.empty())
        command += L" " + QuoteArg(L"/LOG=" + args.logPath);

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESHOWWINDOW;
    startup.wShowWindow = SW_SHOWNORMAL;
    PROCESS_INFORMATION process{};
    std::vector<wchar_t> mutableCommand(command.begin(), command.end());
    mutableCommand.push_back(L'\0');
    if (!CreateProcessW(tempExe.c_str(), mutableCommand.data(), nullptr, nullptr, FALSE, 0,
                        nullptr, nullptr, &startup, &process)) {
        error = std::wstring(Loc(L"无法启动卸载程序：", L"Could not start the uninstaller: ",
                                 L"Impossible de démarrer le désinstalleur : ")) + FormatWin32Error(GetLastError());
        DeleteFileW(tempExe.c_str());
        return false;
    }
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    return true;
}

bool ResolveUninstallDirectory(const ParsedArgs& args, std::wstring& installDir, std::wstring& error)
{
    if (args.hasInstallDir)
        return NormalizeInstallPath(args.installDir, installDir, error);
    // Prefer the directory containing uninstall.exe when it is a valid install,
    // even if the uninstall registry entry was removed or points elsewhere.
    const std::wstring moduleDir = ModuleDir();
    if (IsVexoInstallDir(moduleDir) || FileExists(JoinPath(moduleDir, kUninstallExe)))
        return NormalizeInstallPath(moduleDir, installDir, error);
    const InstallInfo info = ReadInstallInfo();
    if (!info.installLocation.empty() && NormalizeInstallPath(info.installLocation, installDir, error))
        return true;
    error = Loc(L"未找到 Vexo 的安装目录。请确认 Vexo 已安装，或使用 /D=<路径> 指定原安装目录。",
                L"The Vexo installation folder was not found. Verify that Vexo is installed, or specify the original folder with /D=<path>.",
                L"Le dossier d'installation de Vexo est introuvable. Vérifiez que Vexo est installé ou indiquez le dossier d'origine avec /D=<chemin>.");
    return false;
}

int RunUninstaller(HINSTANCE instance, const ParsedArgs& args, const std::wstring& modulePath)
{
    std::wstring installDir;
    std::wstring error;

    if (!args.fromTemp) {
        if (!ResolveUninstallDirectory(args, installDir, error)) {
            ShowMessage(error, MB_ICONERROR, args.silent);
            return 1;
        }
        if (!RelaunchUninstallerFromTemp(modulePath, installDir, args, error)) {
            ShowMessage(error, MB_ICONERROR, args.silent);
            return 1;
        }
        return 0;
    }

    // The temporary copy removes the installation so uninstall.exe itself is not locked.
    if (!ResolveUninstallDirectory(args, installDir, error)) {
        ShowMessage(error, MB_ICONERROR, args.silent);
        ScheduleSelfDelete(modulePath);
        return 1;
    }

    if (args.silent) {
        const std::vector<DWORD> running = FindRunningProcessesInDir(installDir);
        if (!running.empty()) {
            TerminateProcesses(running);
            if (!FindRunningProcessesInDir(installDir).empty()) {
                error = Loc(L"无法关闭正在运行的 Vexo，卸载已取消。",
                            L"Could not close the running Vexo process; uninstall cancelled.",
                            L"Impossible de fermer Vexo ; désinstallation annulée.");
                ShowMessage(error, MB_ICONERROR, true);
                ScheduleSelfDelete(modulePath);
                return 3;
            }
        }
        UninstallOptions options;
        options.installDir = installDir;
        options.removeUserData = args.purgeData;
        options.silent = true;
        options.fromTemp = true;
        options.logPath = args.logPath;
        const OpResult result = UninstallVexo(options, {});
        if (!result.ok) {
            ShowMessage(result.error.empty()
                            ? std::wstring(Loc(L"卸载失败。", L"Uninstall failed.", L"Échec de la désinstallation."))
                            : result.error,
                        MB_ICONERROR, true);
        } else {
            ShowMessage(std::wstring(Loc(L"已从以下位置卸载 Vexo：", L"Uninstalled Vexo from ",
                                         L"Vexo a été désinstallé de : ")) + installDir,
                        MB_ICONINFORMATION, true);
            if (!result.warning.empty())
                LogLine(result.warning);
        }
        ScheduleSelfDelete(modulePath);
        return result.ok ? 0 : 1;
    }

    UninstallOptions options;
    options.installDir = installDir;
    options.removeUserData = args.purgeData;
    options.silent = false;
    options.fromTemp = true;
    options.logPath = args.logPath;
    bool succeeded = false;
    RunUninstallerWindow(instance, options, &succeeded);
    ScheduleSelfDelete(modulePath);
    return 0;
}

int RunInstaller(HINSTANCE instance, const ParsedArgs& args, const std::wstring& modulePath)
{
    (void)modulePath;
    std::wstring previousVersion;
    std::wstring installDir;
    std::wstring error;
    if (!ResolveInstallDir(args, installDir, error, &previousVersion)) {
        ShowMessage(error, MB_ICONERROR, args.silent);
        return 2;
    }

    const InstallInfo info = ReadInstallInfo();
    const bool upgrade = info.installed && !info.installLocation.empty() && !args.hasInstallDir &&
                         IsVexoInstallDir(NormalizeDir(info.installLocation));

    if (args.silent) {
        if (!ValidateInstallDestination(installDir, error)) {
            ShowMessage(error, MB_ICONERROR, true);
            return 1;
        }
        if (!FindRunningProcessesInDir(installDir).empty()) {
            ShowMessage(Loc(L"Vexo 正在运行，请先关闭 Vexo 后再安装。",
                            L"Vexo is running. Close Vexo before installing.",
                            L"Vexo est en cours d'exécution. Fermez Vexo avant de l'installer."),
                        MB_ICONERROR, true);
            return 3;
        }
        InstallOptions options;
        options.installDir = installDir;
        options.desktopShortcut = !args.noDesktop;
        options.startMenuShortcut = !args.noStartMenu;
        options.fileAssociations = !args.noAssociations;
        options.launchApp = args.run && !args.noLaunch;
        options.silent = true;
        options.logPath = args.logPath;
        const OpResult result = InstallVexo(options, {});
        if (!result.ok) {
            ShowMessage(result.error.empty()
                            ? std::wstring(Loc(L"安装失败。", L"Installation failed.", L"Échec de l'installation."))
                            : result.error,
                        MB_ICONERROR, true);
            return 1;
        }
        if (options.launchApp) {
            const std::wstring exe = JoinPath(installDir, L"vexo.exe");
            if (!LaunchProcess(exe, L"", installDir))
                LogLine(L"Warning: could not launch Vexo after silent install");
        }
        if (!result.warning.empty())
            LogLine(result.warning);
        ShowMessage(std::wstring(Loc(L"已将 Vexo ", L"Installed Vexo ", L"Vexo ")) + kVersion +
                        Loc(L" 安装到 ", L" to ", L" installé dans ") + installDir,
                    MB_ICONINFORMATION, true);
        return 0;
    }

    InstallerStartInfo start;
    start.installDir = installDir;
    start.previousVersion = previousVersion;
    start.upgrade = upgrade;
    start.initialDesktop = !args.noDesktop;
    start.initialStartMenu = !args.noStartMenu;
    start.initialAssociations = !args.noAssociations;
    start.initialRun = !args.noLaunch;
    start.logPath = args.logPath;
    return RunInstallerWindow(instance, start);
}

int RunApplication(HINSTANCE instance)
{
    const std::wstring modulePath = ModulePath();
    ParsedArgs args;
    if (!ParseArgs(args)) {
        if (!args.logPath.empty())
            LogInit(args.logPath);
        ShowMessage(args.error, MB_ICONERROR, args.silent);
        return 2;
    }
    if (args.hasLanguage) {
        UiLanguage language = UiLanguage::English;
        if (!ParseLanguage(args.language, language)) {
            ShowMessage(std::wstring(Loc(L"不支持的界面语言：", L"Unsupported interface language: ",
                                         L"Langue d'interface non prise en charge : ")) +
                            args.language + Loc(L"（支持 zh、en、fr）。", L" (supported: zh, en, fr).",
                                                L" (pris en charge : zh, en, fr)."),
                        MB_ICONERROR, args.silent);
            return 2;
        }
        SetLanguage(language);
    }
    const bool uninstallMode = args.uninstall || IsUninstallerExecutable(modulePath);
    if (!args.hasLanguage && uninstallMode) {
        UiLanguage savedLanguage = UiLanguage::English;
        if (ParseLanguage(Trim(RegGetString(HKCU, kUninstallKey, L"Language")), savedLanguage))
            SetLanguage(savedLanguage);
    }
    if (args.help) {
        ShowUsage();
        return 0;
    }
    if (!args.logPath.empty())
        LogInit(args.logPath);

    if (uninstallMode)
        return RunUninstaller(instance, args, modulePath);
    return RunInstaller(instance, args, modulePath);
}

} // namespace

int WINAPI wWinMain(HINSTANCE instance, HINSTANCE, PWSTR, int)
{
    SetLanguage(DetectSystemLanguage());
    INITCOMMONCONTROLSEX controls{};
    controls.dwSize = sizeof(controls);
    controls.dwICC = ICC_STANDARD_CLASSES | ICC_LINK_CLASS | ICC_PROGRESS_CLASS | ICC_WIN95_CLASSES;
    InitCommonControlsEx(&controls);

    const HRESULT ole = OleInitialize(nullptr);
    const int result = RunApplication(instance);
    if (SUCCEEDED(ole))
        OleUninitialize();
    return result;
}
