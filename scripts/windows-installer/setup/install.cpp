#include "install.h"
#include "registry.h"
#include "util.h"
#include "../../../src/shell/windows_registration.h"

#include <algorithm>
#include <cstdio>
#include <set>
#include <cwchar>

namespace vexo {
namespace {

namespace fs = std::filesystem;

struct FileDeletionState {
    std::vector<std::wstring> failures;
    bool pendingReboot = false;
    size_t removed = 0;
};

// A negative percent updates only the detailed log; 0..100 updates progress.
void Report(const ProgressFn& progress, int percent, const std::wstring& detail = {})
{
    if (progress)
        progress(percent < 0 ? -1 : std::clamp(percent, 0, 100), detail);
    if (!detail.empty())
        LogLine(detail);
}

std::wstring FormatBytes(uint64_t bytes)
{
    wchar_t buffer[64];
    if (bytes >= 1024ull * 1024ull)
        swprintf(buffer, std::size(buffer), L"%.1f MB", static_cast<double>(bytes) / (1024.0 * 1024.0));
    else if (bytes >= 1024ull)
        swprintf(buffer, std::size(buffer), L"%.1f KB", static_cast<double>(bytes) / 1024.0);
    else
        swprintf(buffer, std::size(buffer), Loc(L"%llu 字节", L"%llu bytes", L"%llu octets"),
                 static_cast<unsigned long long>(bytes));
    return buffer;
}

void MakeWritableRecursive(const fs::path& path)
{
    const DWORD attrs = GetFileAttributesW(path.c_str());
    if (attrs == INVALID_FILE_ATTRIBUTES)
        return;
    if (!(attrs & FILE_ATTRIBUTE_DIRECTORY)) {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        return;
    }
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    WIN32_FIND_DATAW data{};
    const fs::path pattern = path / L"*";
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
        return;
    do {
        if (wcscmp(data.cFileName, L".") == 0 || wcscmp(data.cFileName, L"..") == 0)
            continue;
        MakeWritableRecursive(path / data.cFileName);
    } while (FindNextFileW(find, &data));
    FindClose(find);
}

void RemoveTree(const fs::path& path)
{
    std::error_code ec;
    if (!fs::exists(path, ec))
        return;
    MakeWritableRecursive(path);
    fs::remove_all(path, ec);
    if (ec)
        LogLine(L"Could not fully remove " + path.wstring() + L": " + FormatWin32Error(static_cast<DWORD>(ec.value())));
}

bool CreateDirectories(const fs::path& path, std::wstring& error)
{
    std::error_code ec;
    fs::create_directories(path, ec);
    if (ec) {
        error = std::wstring(Loc(L"无法创建文件夹 ", L"Could not create the folder ", L"Impossible de créer le dossier ")) +
                path.wstring() + Loc(L"：", L": ", L" : ") + FormatWin32Error(static_cast<DWORD>(ec.value()));
        return false;
    }
    if (!fs::is_directory(path, ec)) {
        error = std::wstring(Loc(L"路径被同名文件占用：", L"The path is occupied by a file with the same name: ",
                                 L"Le chemin est occupé par un fichier du même nom : ")) + path.wstring();
        return false;
    }
    return true;
}

bool WriteManifest(const fs::path& staging, const std::vector<std::wstring>& relativePaths, std::wstring& error)
{
    std::wstring content;
    content.push_back(static_cast<wchar_t>(0xFEFF));
    for (const auto& relative : relativePaths) {
        content += relative;
        content += L"\r\n";
    }
    const fs::path path = staging / kManifestName;
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        error = std::wstring(Loc(L"无法写入安装清单：", L"Could not write the install manifest: ",
                                 L"Impossible d'écrire le manifeste d'installation : ")) +
                FormatWin32Error(GetLastError());
        return false;
    }
    DWORD written = 0;
    const BOOL ok = WriteFile(handle, content.data(), static_cast<DWORD>(content.size() * sizeof(wchar_t)),
                              &written, nullptr);
    const DWORD lastError = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(handle);
    if (!ok || written != content.size() * sizeof(wchar_t)) {
        error = std::wstring(Loc(L"无法写入安装清单：", L"Could not write the install manifest: ",
                                 L"Impossible d'écrire le manifeste d'installation : ")) +
                FormatWin32Error(lastError);
        return false;
    }
    return true;
}

bool CollectStagedFiles(const fs::path& staging, std::vector<std::wstring>& relativePaths,
                        uint64_t& totalBytes, std::wstring& error)
{
    relativePaths.clear();
    totalBytes = 0;
    std::error_code ec;
    fs::recursive_directory_iterator it(staging, fs::directory_options::skip_permission_denied, ec);
    const fs::recursive_directory_iterator end;
    if (ec) {
        error = std::wstring(Loc(L"无法读取释放后的安装文件：", L"Could not read the extracted application files: ",
                                 L"Impossible de lire les fichiers extraits : ")) +
                FormatWin32Error(static_cast<DWORD>(ec.value()));
        return false;
    }
    for (; it != end; it.increment(ec)) {
        if (ec) {
            error = std::wstring(Loc(L"无法读取释放后的安装文件：", L"Could not read the extracted application files: ",
                                     L"Impossible de lire les fichiers extraits : ")) +
                    FormatWin32Error(static_cast<DWORD>(ec.value()));
            return false;
        }
        std::error_code fileEc;
        if (!it->is_regular_file(fileEc) || fileEc)
            continue;
        const fs::path relative = it->path().lexically_relative(staging);
        if (relative.empty()) {
            error = Loc(L"安装文件列表无效。", L"The installation file list is invalid.",
                        L"La liste des fichiers d'installation est non valide.");
            return false;
        }
        const uint64_t size = it->file_size(fileEc);
        if (fileEc) {
            error = std::wstring(Loc(L"无法读取文件大小：", L"Could not read file size: ",
                                     L"Impossible de lire la taille du fichier : ")) + it->path().wstring();
            return false;
        }
        relativePaths.push_back(relative.generic_wstring());
        totalBytes += size;
    }
    std::sort(relativePaths.begin(), relativePaths.end());
    return true;
}

void DeleteTempTool(const std::wstring& path)
{
    SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
    if (DeleteFileW(path.c_str()))
        return;
    const DWORD error = GetLastError();
    if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
        return;
    LogLine(L"Could not delete temporary extractor " + path + L": " + FormatWin32Error(error));
    ScheduleDeleteOnReboot(path);
}

bool ExtractApplicationArchive(const fs::path& staging, std::wstring& error)
{
    std::vector<unsigned char> tool;
    if (!ReadEmbeddedResource(kRes7zr, tool) || tool.size() < 16384) {
        error = Loc(L"安装包中缺少 7z 解压组件，无法释放程序文件。",
                    L"The 7z extraction component is missing from the installer; application files cannot be extracted.",
                    L"Le composant d'extraction 7z est absent du programme d'installation ; impossible d'extraire les fichiers.");
        return false;
    }
    const std::wstring tempDir = GetTempDir();
    if (tempDir.empty()) {
        error = Loc(L"无法定位临时文件夹，无法释放程序文件。",
                    L"The temporary folder could not be located; application files cannot be extracted.",
                    L"Impossible de localiser le dossier temporaire ; les fichiers ne peuvent pas être extraits.");
        return false;
    }
    const std::wstring toolPath = JoinPath(tempDir, L"vexo-7zr-" + std::to_wstring(GetCurrentProcessId()) +
                                                        L"-" + std::to_wstring(GetTickCount64()) + L".exe");
    if (!WriteAllBytes(toolPath, tool.data(), tool.size())) {
        error = std::wstring(Loc(L"无法准备 7z 解压组件：", L"Could not prepare the 7z extraction component: ",
                                 L"Impossible de préparer le composant d'extraction 7z : ")) +
                FormatWin32Error(GetLastError());
        return false;
    }

    const std::wstring command = QuoteArg(toolPath) + L" x " + QuoteArg(ModulePath()) + L" " +
                                 QuoteArg(L"-o" + staging.wstring()) + L" -y -bso0 -bse0 -bsp0";
    std::vector<wchar_t> mutableCommand(command.begin(), command.end());
    mutableCommand.push_back(L'\0');
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(toolPath.c_str(), mutableCommand.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, nullptr, &startup, &process)) {
        const DWORD launchError = GetLastError();
        DeleteTempTool(toolPath);
        error = std::wstring(Loc(L"无法启动 7z 解压组件：", L"Could not start the 7z extraction component: ",
                                 L"Impossible de démarrer le composant d'extraction 7z : ")) +
                FormatWin32Error(launchError);
        return false;
    }
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 0;
    if (!GetExitCodeProcess(process.hProcess, &exitCode))
        exitCode = 1;
    CloseHandle(process.hThread);
    CloseHandle(process.hProcess);
    DeleteTempTool(toolPath);
    if (exitCode != 0) {
        error = std::wstring(Loc(L"释放安装文件失败（7z 错误码 ", L"Could not extract the installation files (7z error code ",
                                 L"Impossible d'extraire les fichiers d'installation (code d'erreur 7z ")) +
                std::to_wstring(exitCode) +
                Loc(L"）。请确认安装包完整后重试。",
                    L"). Verify that the installer is complete and try again.",
                    L"). Vérifiez que le programme d'installation est complet puis réessayez.");
        LogLine(error);
        return false;
    }
    return true;
}

bool IsSafeRelativePath(const std::wstring& text)
{
    if (text.empty())
        return false;
    std::wstring normalized = text;
    for (auto& ch : normalized) {
        if (ch == L'/')
            ch = L'\\';
    }
    const fs::path relative(normalized);
    if (relative.is_absolute() || relative.has_root_name() || relative.has_root_directory())
        return false;
    for (const auto& part : relative) {
        if (part == L".." || part == L".")
            return false;
    }
    return true;
}

bool ReadManifest(const std::wstring& dir, std::vector<std::wstring>& relativePaths)
{
    relativePaths.clear();
    const std::wstring path = JoinPath(dir, kManifestName);
    HANDLE handle = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE)
        return false;
    LARGE_INTEGER size{};
    if (!GetFileSizeEx(handle, &size) || size.QuadPart <= 0 || size.QuadPart > 32 * 1024 * 1024) {
        CloseHandle(handle);
        return false;
    }
    std::vector<wchar_t> buffer(static_cast<size_t>(size.QuadPart) / sizeof(wchar_t) + 1, L'\0');
    DWORD read = 0;
    const BOOL ok = ReadFile(handle, buffer.data(), static_cast<DWORD>(size.QuadPart), &read, nullptr);
    CloseHandle(handle);
    if (!ok || read != size.QuadPart || read % sizeof(wchar_t) || buffer[0] != 0xFEFF ||
        buffer[read / sizeof(wchar_t) - 1] != L'\n')
        return false;
    size_t count = read / sizeof(wchar_t);
    size_t start = (count > 0 && buffer[0] == 0xFEFF) ? 1 : 0;
    std::wstring current;
    for (size_t i = start; i <= count; ++i) {
        const wchar_t ch = i < count ? buffer[i] : L'\n';
        if (ch == L'\r')
            continue;
        if (ch == L'\n') {
            if (!current.empty()) {
                if (!IsSafeRelativePath(current) || EqualsNoCase(current, kManifestName) ||
                    current.find(L'\0') != std::wstring::npos || current.find(L':') != std::wstring::npos)
                    return false;
                relativePaths.push_back(fs::path(current).generic_wstring());
            }
            current.clear();
        } else {
            current.push_back(ch);
        }
    }
    return std::find(relativePaths.begin(), relativePaths.end(), L"vexo.exe") != relativePaths.end()
        && std::find(relativePaths.begin(), relativePaths.end(), kUninstallExe) != relativePaths.end();
}

bool PreserveExtraFiles(const fs::path& backup, const fs::path& staging, std::wstring& error)
{
    std::vector<std::wstring> files;
    std::error_code ec;
    if (fs::is_empty(backup, ec) && !ec)
        return true;
    if (!ReadManifest(backup.wstring(), files)) {
        error = Loc(L"旧安装清单缺失或损坏，请选择空目录安装。",
                    L"Missing or invalid install manifest. Choose an empty folder.",
                    L"Manifeste absent ou invalide. Choisissez un dossier vide.");
        return false;
    }
    const std::set<std::wstring> managed(files.begin(), files.end());
    fs::recursive_directory_iterator it(backup, ec), end;
    for (; !ec && it != end; it.increment(ec)) {
        const auto relative = it->path().lexically_relative(backup);
        const auto target = staging / relative;
        const DWORD attrs = GetFileAttributesW(it->path().c_str());
        if (attrs == INVALID_FILE_ATTRIBUTES || (attrs & FILE_ATTRIBUTE_REPARSE_POINT)) {
            ec = std::make_error_code(std::errc::operation_not_supported);
            break;
        }
        if (attrs & FILE_ATTRIBUTE_DIRECTORY) {
            fs::create_directory(target, ec);
        } else if (relative != kManifestName && !managed.count(relative.generic_wstring())) {
            // Never overwrite a user file with a newly introduced package file.
            fs::copy_file(it->path(), target, fs::copy_options::none, ec);
        }
        if (ec)
            break;
    }
    if (!ec)
        return true;
    error = std::wstring(Loc(L"无法保留原目录中的文件，已停止升级：",
                             L"Upgrade stopped because existing files could not be preserved: ",
                             L"Mise à niveau interrompue, impossible de conserver les fichiers : ")) +
            FormatWin32Error(static_cast<DWORD>(ec.value()));
    return false;
}

bool DeleteFileScheduled(const std::wstring& path, FileDeletionState& state)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    if (attributes == INVALID_FILE_ATTRIBUTES) {
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return true;
    } else if (attributes & FILE_ATTRIBUTE_DIRECTORY) {
        state.failures.push_back(path + L": " + FormatWin32Error(ERROR_DIRECTORY));
        return false;
    } else {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(path.c_str())) {
            ++state.removed;
            return true;
        }
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return true;
        if (MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT)) {
            state.pendingReboot = true;
            ++state.removed;
            LogLine(L"Scheduled for deletion on reboot: " + path);
            return true;
        }
        state.failures.push_back(path + Loc(L"：", L": ", L" : ") + FormatWin32Error(error));
        LogLine(L"Failed to delete " + path + L": " + FormatWin32Error(error));
        return false;
    }
    state.failures.push_back(path + L": " + FormatWin32Error(GetLastError()));
    return false;
}

std::wstring EnvOrKnown(const KNOWNFOLDERID& id, const wchar_t* envName)
{
    std::wstring dir = KnownFolder(id);
    if (!dir.empty())
        return dir;
    wchar_t buffer[32768];
    const DWORD length = GetEnvironmentVariableW(envName, buffer, static_cast<DWORD>(std::size(buffer)));
    return length > 0 && length < std::size(buffer) ? std::wstring(buffer, length) : std::wstring{};
}

void PurgeUserData(OpResult& result)
{
    const std::wstring localRoot = JoinPath(EnvOrKnown(FOLDERID_LocalAppData, L"LOCALAPPDATA"),
                                            L"Vexo\\Vexo");
    const std::wstring roamingRoot = JoinPath(EnvOrKnown(FOLDERID_RoamingAppData, L"APPDATA"),
                                              L"Vexo\\Vexo");
    for (const std::wstring& root : {localRoot, roamingRoot}) {
        if (root.size() > 8) {
            std::error_code ec;
            if (fs::exists(root, ec)) {
                RemoveTree(root);
                if (fs::exists(root, ec)) {
                    if (!result.warning.empty())
                        result.warning += L"\n";
                    result.warning += std::wstring(Loc(L"部分设置或缓存文件未能删除：",
                                                       L"Some settings or cache files could not be deleted: ",
                                                       L"Certains paramètres ou fichiers de cache n'ont pas pu être supprimés : ")) + root;
                }
            }
        }
    }
    if (!RegDeleteTreeIfExists(HKCU, L"Software\\Vexo\\Vexo", nullptr)) {
        if (!result.warning.empty())
            result.warning += L"\n";
        result.warning += Loc(L"无法删除注册表中的 Vexo 设置。",
                              L"Could not delete the Vexo settings from the registry.",
                              L"Impossible de supprimer les paramètres Vexo du registre.");
    }
}

} // namespace

bool ValidateInstallDestination(const std::wstring& dir, std::wstring& error)
{
    error.clear();
    if (dir.empty()) {
        error = Loc(L"安装位置不能为空。", L"The install location cannot be empty.",
                    L"Le dossier d'installation ne peut pas être vide.");
        return false;
    }
    if (FileExists(dir)) {
        error = std::wstring(Loc(L"所选路径是一个文件，无法作为安装目录：",
                                 L"The selected path is a file and cannot be used as an installation folder: ",
                                 L"Le chemin sélectionné est un fichier et ne peut pas servir de dossier d'installation : ")) + dir;
        return false;
    }
    if (DirExists(dir)) {
        if (!IsVexoInstallDir(dir) && !IsDirEmpty(dir)) {
            error = Loc(L"所选文件夹不是空的，并且不是已有的 Vexo 安装目录。\n请选择一个空文件夹或其他位置。",
                        L"The selected folder is not empty and is not an existing Vexo installation folder.\nChoose an empty folder or another location.",
                        L"Le dossier sélectionné n'est pas vide et n'est pas un dossier d'installation Vexo existant.\nChoisissez un dossier vide ou un autre emplacement.");
            return false;
        }
        const DWORD attributes = GetFileAttributesW(dir.c_str());
        if (attributes == INVALID_FILE_ATTRIBUTES || !(attributes & FILE_ATTRIBUTE_DIRECTORY))
            return false;
    }
    return true;
}

OpResult InstallVexo(const InstallOptions& options, const ProgressFn& progress)
{
    OpResult result;
    const std::wstring dir = NormalizeDir(options.installDir);
    LogLine(L"Installing " + std::wstring(kAppName) + L" " + kVersion + L" to " + dir);
    Report(progress, 0, std::wstring(Loc(L"开始安装 Vexo ", L"Starting Vexo ", L"Démarrage de l'installation de Vexo ")) +
                             kVersion +
                             Loc(L"，目标位置：", L", target location: ", L", emplacement cible : ") + dir);

    if (!ValidateInstallDestination(dir, result.error)) {
        LogLine(result.error);
        return result;
    }
    if (!FindRunningProcessesInDir(dir).empty()) {
        result.error = Loc(L"Vexo 正在运行，请先关闭 Vexo 后再安装。",
                           L"Vexo is running. Close Vexo before installing.",
                           L"Vexo est en cours d'exécution. Fermez Vexo avant de l'installer.");
        LogLine(result.error);
        return result;
    }
    Report(progress, 2, Loc(L"安装位置与运行状态检查通过",
                            L"Install location and running-process checks passed",
                            L"Vérification du dossier d'installation et des processus terminée"));

    const InstallInfo oldInfo = ReadInstallInfo();
    const UninstallEntrySnapshot oldEntry = SnapshotUninstallEntry();
    const bool oldDesktop = DesktopShortcutExists();
    const bool oldStartMenu = StartMenuShortcutExists();
    const bool oldAssoc = oldEntry.exists && !oldInfo.installLocation.empty() &&
                          FileAssociationsOwnedBy(oldInfo.installLocation);

    std::error_code ec;
    const fs::path finalPath(dir);
    const fs::path parent = finalPath.parent_path();
    if (parent.empty()) {
        result.error = Loc(L"安装路径无效。", L"Invalid install path.", L"Chemin d'installation non valide.");
        return result;
    }
    if (!CreateDirectories(parent, result.error))
        return result;

    const std::wstring suffix = std::to_wstring(GetCurrentProcessId()) + L"-" +
                                std::to_wstring(GetTickCount64());
    const fs::path staging = parent / (L".vexo-staging-" + suffix);
    const fs::path backup = parent / (L".vexo-backup-" + suffix);
    RemoveTree(staging);
    if (!CreateDirectories(staging, result.error))
        return result;

    bool committed = false;
    bool haveBackup = false;
    auto cleanupStaging = [&]() { RemoveTree(staging); };

    // Extract the real application files directly into the staging directory
    // with the embedded 7zr engine. No temporary copy is unpacked before the
    // wizard starts, and no second file copy is needed afterwards.
    Report(progress, 4, Loc(L"正在使用内嵌 7zr（7-Zip 26.06）把实际程序文件直接释放到暂存目录...",
                            L"Extracting the actual application files directly into the staging folder with embedded 7zr (7-Zip 26.06)...",
                            L"Extraction directe des fichiers de l'application dans le dossier temporaire avec 7zr intégré (7-Zip 26.06)..."));
    if (!ExtractApplicationArchive(staging, result.error)) {
        LogLine(result.error);
        cleanupStaging();
        return result;
    }
    Report(progress, 82, Loc(L"实际程序文件已释放到暂存目录",
                             L"Application files extracted to the staging folder",
                             L"Fichiers de l'application extraits dans le dossier temporaire"));

    std::vector<std::wstring> installedFiles;
    uint64_t totalBytes = 0;
    if (!CollectStagedFiles(staging, installedFiles, totalBytes, result.error) || installedFiles.empty()) {
        if (result.error.empty())
            result.error = Loc(L"安装包中没有任何程序文件。", L"The installer contains no application files.",
                               L"Le programme d'installation ne contient aucun fichier d'application.");
        LogLine(result.error);
        cleanupStaging();
        return result;
    }
    if (!FileExists((staging / L"vexo.exe").wstring()) || !FileExists((staging / kUninstallExe).wstring())) {
        result.error = Loc(L"安装文件不完整：未在安装包中找到 vexo.exe 或卸载程序。",
                           L"The installer is incomplete: vexo.exe or the uninstaller was not found in the archive.",
                           L"Le programme d'installation est incomplet : vexo.exe ou le désinstalleur est introuvable dans l'archive.");
        LogLine(result.error);
        cleanupStaging();
        return result;
    }
    Report(progress, 84, std::wstring(Loc(L"已校验 vexo.exe 与卸载程序，共 ",
                                          L"Verified vexo.exe and the uninstaller: ",
                                          L"Vexo.exe et le désinstalleur vérifiés : ")) +
                             std::to_wstring(installedFiles.size()) +
                             Loc(L" 个文件（", L" files (", L" fichiers (") + FormatBytes(totalBytes) + L")");
    if (!WriteManifest(staging, installedFiles, result.error)) {
        LogLine(result.error);
        cleanupStaging();
        return result;
    }
    const uint64_t manifestBytes = fs::file_size(staging / kManifestName, ec);
    const uint64_t installedBytes = totalBytes + (ec ? 0 : manifestBytes);
    Report(progress, 87, std::wstring(Loc(L"已写入安装清单（", L"Install manifest written (",
                                          L"Manifeste d'installation écrit (")) + FormatBytes(installedBytes) + L")");

    const bool finalExisted = DirExists(dir);
    Report(progress, 88, finalExisted ? Loc(L"正在备份旧版本并替换安装目录...",
                                            L"Backing up the previous version and replacing the installation folder...",
                                            L"Sauvegarde de la version précédente et remplacement du dossier d'installation...")
                                      : Loc(L"正在写入安装目录...", L"Writing the installation folder...",
                                            L"Écriture du dossier d'installation..."));
    if (finalExisted) {
        RemoveTree(backup);
        if (!MoveFileExW(finalPath.c_str(), backup.c_str(), 0)) {
            result.error = std::wstring(Loc(L"无法替换现有安装目录，请关闭正在使用该目录的程序后重试：\n",
                                            L"Could not replace the existing installation folder. Close programs using it and try again:\n",
                                            L"Impossible de remplacer le dossier d'installation existant. Fermez les programmes qui l'utilisent puis réessayez :\n")) +
                           FormatWin32Error(GetLastError());
            LogLine(result.error);
            cleanupStaging();
            return result;
        }
        haveBackup = true;
        // The new manifest is already written, so copied files remain user-owned.
        if (!PreserveExtraFiles(backup, staging, result.error)) {
            if (!MoveFileExW(backup.c_str(), finalPath.c_str(), 0))
                result.error += L"\n" + backup.wstring();
            cleanupStaging();
            return result;
        }
    }
    if (!MoveFileExW(staging.c_str(), finalPath.c_str(), 0)) {
        const DWORD moveError = GetLastError();
        if (haveBackup)
            MoveFileExW(backup.c_str(), finalPath.c_str(), 0);
        result.error = std::wstring(Loc(L"无法写入安装目录：", L"Could not write to the installation folder: ",
                                        L"Impossible d'écrire dans le dossier d'installation : ")) +
                       FormatWin32Error(moveError);
        LogLine(result.error);
        cleanupStaging();
        return result;
    }
    committed = true;
    Report(progress, 90, finalExisted ? Loc(L"新版本安装目录已替换完成",
                                            L"Installation folder replaced with the new version",
                                            L"Dossier d'installation remplacé par la nouvelle version")
                                      : Loc(L"安装目录已创建", L"Installation folder created",
                                            L"Dossier d'installation créé"));

    auto rollback = [&]() {
        LogLine(L"Install failed after commit, rolling back");
        Report(progress, -1, Loc(L"安装步骤失败，正在回滚文件与注册信息...",
                                 L"An installation step failed; rolling back files and registry entries...",
                                 L"Une étape de l'installation a échoué ; restauration des fichiers et du registre..."));
        if (committed) {
            RemoveTree(finalPath);
            if (haveBackup) {
                if (!MoveFileExW(backup.c_str(), finalPath.c_str(), 0)) {
                    LogLine(L"Could not restore backup directory: " + FormatWin32Error(GetLastError()));
                }
                haveBackup = false;
            }
        }
        RemoveVexoShortcuts(true, true, true);
        std::wstring ignored;
        if (oldEntry.exists && !oldInfo.installLocation.empty()) {
            CreateVexoShortcuts(oldInfo.installLocation, oldDesktop, oldStartMenu, ignored);
            if (oldAssoc)
                RegisterFileAssociations(oldInfo.installLocation, ignored);
            else {
                bool changed = false;
                UnregisterFileAssociations(dir, changed);
            }
            RestoreUninstallEntry(oldEntry);
        } else {
            bool changed = false;
            UnregisterFileAssociations(dir, changed);
            RemoveVexoShortcuts(true, true, true);
            RestoreUninstallEntry(oldEntry);
        }
        cleanupStaging();
        Report(progress, -1, Loc(L"回滚完成", L"Rollback complete", L"Restauration terminée"));
    };

    Report(progress, 91, Loc(L"正在更新快捷方式...", L"Updating shortcuts...", L"Mise à jour des raccourcis..."));
    auto runStep = [&](auto action, bool optional, const wchar_t* success) {
        std::wstring error;
        while (!action(error)) {
            LogLine(error);
            const int choice = options.onFailure && !options.silent
                ? options.onFailure(error, optional) : IDCANCEL;
            if (choice == IDRETRY) {
                error.clear();
                continue;
            }
            if (optional && choice == IDIGNORE) {
                const auto note = std::wstring(Loc(L"已跳过：", L"Skipped: ", L"Ignoré : ")) + error;
                Report(progress, -1, note);
                result.warning += note + L"\n";
                return true;
            }
            result.error = error;
            rollback();
            return false;
        }
        Report(progress, -1, success);
        return true;
    };

    RemoveVexoShortcuts(true, true, true);
    if (options.desktopShortcut && !runStep([&](auto& error) {
            return CreateVexoShortcuts(dir, true, false, error);
        }, true, Loc(L"已创建桌面快捷方式", L"Desktop shortcut created", L"Raccourci Bureau créé")))
        return result;
    if (options.startMenuShortcut && !runStep([&](auto& error) {
            return CreateVexoShortcuts(dir, false, true, error);
        }, true, Loc(L"已创建开始菜单快捷方式", L"Start menu shortcuts created", L"Raccourcis du menu Démarrer créés")))
        return result;

    Report(progress, 94, Loc(L"正在写入卸载注册表信息...", L"Writing uninstall registry entries...",
                             L"Écriture des entrées de désinstallation dans le registre..."));
    if (!runStep([&](auto& error) {
            return WriteUninstallEntry(options, installedBytes, error);
        }, false, Loc(L"卸载信息已写入", L"Uninstall entry written", L"Entrée de désinstallation créée")))
        return result;

    Report(progress, 96);
    if (options.fileAssociations) {
        if (!runStep([&](auto& error) {
                if (RegisterFileAssociations(dir, error))
                    return true;
                bool changed = false;
                UnregisterFileAssociations(dir, changed);
                if (oldAssoc) {
                    std::wstring ignored;
                    RegisterFileAssociations(oldInfo.installLocation, ignored);
                }
                return false;
            }, true, Loc(L"已注册文件关联", L"File associations registered", L"Associations enregistrées")))
            return result;
    } else if (!runStep([&](auto& error) {
            bool changed = false;
            if (UnregisterFileAssociations(dir, changed) &&
                (oldInfo.installLocation.empty() || SamePath(oldInfo.installLocation, dir) ||
                 UnregisterFileAssociations(oldInfo.installLocation, changed)))
                return true;
            error = Loc(L"无法清理文件关联。", L"Could not remove file associations.",
                        L"Impossible de supprimer les associations.");
            return false;
        }, true, Loc(L"已清理文件关联", L"File associations removed", L"Associations supprimées")))
        return result;

    if (haveBackup) {
        RemoveTree(backup);
        if (DirExists(backup.wstring())) {
            result.warning += std::wstring(Loc(L"旧版本的部分文件未能删除：",
                                              L"Some files from the previous version could not be deleted: ",
                                              L"Certains fichiers de la version précédente n'ont pas pu être supprimés : ")) + backup.wstring();
            LogLine(result.warning);
            Report(progress, -1, result.warning);
        } else {
            Report(progress, 99, Loc(L"已删除旧版本备份文件", L"Previous-version backup removed",
                                     L"Sauvegarde de la version précédente supprimée"));
        }
    } else {
        Report(progress, 99, Loc(L"无需备份旧版本", L"No previous version to back up", L"Aucune version précédente à sauvegarder"));
    }
    Report(progress, 100, std::wstring(L"Vexo ") + kVersion +
                               Loc(L" 安装完成。", L" installation complete.", L" : installation terminée."));
    result.ok = true;
    LogLine(L"Install completed successfully");
    return result;
}

OpResult UninstallVexo(const UninstallOptions& options, const ProgressFn& progress)
{
    OpResult result;
    const std::wstring dir = NormalizeDir(options.installDir);
    LogLine(L"Uninstalling Vexo from " + dir);
    Report(progress, 0, std::wstring(Loc(L"开始卸载 Vexo，安装目录：", L"Starting Vexo uninstall, installation folder: ",
                                         L"Démarrage de la désinstallation de Vexo, dossier d'installation : ")) + dir);

    if (dir.empty()) {
        result.error = Loc(L"未指定 Vexo 安装目录。", L"No Vexo installation folder was specified.",
                           L"Aucun dossier d'installation de Vexo n'a été indiqué.");
        return result;
    }
    if (!FindRunningProcessesInDir(dir).empty()) {
        result.error = Loc(L"Vexo 仍在运行，请先关闭 Vexo 后再卸载。",
                           L"Vexo is still running. Close Vexo before uninstalling.",
                           L"Vexo est toujours en cours d'exécution. Fermez Vexo avant de le désinstaller.");
        return result;
    }
    Report(progress, 1, Loc(L"运行状态检查通过", L"Running-process check passed",
                            L"Vérification des processus en cours terminée"));

    const std::wstring manifestPath = JoinPath(dir, kManifestName);
    std::vector<std::wstring> relativePaths;
    const bool hasManifest = DirExists(dir) && ReadManifest(dir, relativePaths) && !relativePaths.empty();
    if (DirExists(dir) && !hasManifest) {
        result.error = std::wstring(Loc(L"安装清单缺失或损坏，未删除文件。请恢复清单或手动清理：",
                                        L"Missing or invalid manifest. Restore it or clean up manually: ",
                                        L"Manifeste absent ou invalide. Restaurez-le ou nettoyez manuellement : ")) + dir;
        LogLine(result.error);
        return result;
    }
    if (!DirExists(dir)) {
        Report(progress, 2, Loc(L"安装目录已不存在，继续清理快捷方式与注册信息...",
                                L"The installation folder no longer exists; continuing with shortcuts and registry cleanup...",
                                L"Le dossier d'installation n'existe plus ; nettoyage des raccourcis et du registre..."));
    } else if (hasManifest) {
        Report(progress, 2, std::wstring(Loc(L"已读取安装清单，共 ", L"Install manifest read: ",
                                             L"Manifeste d'installation lu : ")) + std::to_wstring(relativePaths.size()) +
                                 Loc(L" 个文件", L" files", L" fichiers"));
    }
    FileDeletionState state;
    if (hasManifest) {
        size_t completed = 0;
        for (const auto& relative : relativePaths) {
            if (EqualsNoCase(relative, kUninstallExe))
                continue;
            DeleteFileScheduled((fs::path(dir) / relative).wstring(), state);
            Report(progress, 2 + static_cast<int>(++completed * 68 / relativePaths.size()));
        }
        // Keep both retry files until all ordinary files have been removed.
        if (state.failures.empty() && DeleteFileScheduled(JoinPath(dir, kUninstallExe), state))
            DeleteFileScheduled(manifestPath, state);
    }

    if (!state.failures.empty()) {
        result.error = Loc(L"无法删除以下文件：\n", L"Could not delete the following files:\n",
                           L"Impossible de supprimer les fichiers suivants :\n");
        for (size_t i = 0; i < state.failures.size() && i < 4; ++i) {
            if (i > 0)
                result.error += L"\n";
            result.error += state.failures[i];
        }
        if (state.failures.size() > 4)
            result.error += Loc(L"\n……", L"\n...", L"\n...");
        LogLine(result.error);
        Report(progress, -1, Loc(L"删除文件失败，已中止卸载并保留安装清单与卸载条目",
                                 L"File deletion failed; uninstall was stopped and the manifest and uninstall entry were kept",
                                 L"Échec de la suppression des fichiers ; désinstallation interrompue, manifeste et entrée de désinstallation conservés"));
        return result;
    }
    result.pendingReboot = state.pendingReboot;
    Report(progress, 72, std::wstring(Loc(L"已移除 ", L"Removed ", L"Suppression de ")) +
                             std::to_wstring(state.removed) + Loc(L" 个文件", L" files", L" fichiers"));
    if (state.pendingReboot)
        Report(progress, -1, Loc(L"部分被占用的文件已安排在系统重启后删除",
                                 L"Some in-use files were scheduled for deletion after the next restart",
                                 L"Certains fichiers utilisés seront supprimés après le prochain redémarrage"));
    Report(progress, 74);

    std::set<std::wstring> parents;
    for (const auto& relative : relativePaths) {
        for (auto parent = fs::path(relative).parent_path(); !parent.empty(); parent = parent.parent_path())
            parents.insert((fs::path(dir) / parent).wstring());
    }
    std::vector<std::wstring> directories(parents.begin(), parents.end());
    std::sort(directories.begin(), directories.end(), [](const std::wstring& a, const std::wstring& b) {
        return a.size() > b.size();
    });
    for (const auto& folder : directories) {
        SetFileAttributesW(folder.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (!RemoveDirectoryW(folder.c_str())) {
            const DWORD error = GetLastError();
            if (error != ERROR_DIR_NOT_EMPTY && error != ERROR_FILE_NOT_FOUND &&
                error != ERROR_PATH_NOT_FOUND) {
                LogLine(L"Could not remove directory " + folder + L": " + FormatWin32Error(error));
            }
        }
    }
    Report(progress, 80, Loc(L"已清理空目录", L"Empty folders cleaned up", L"Dossiers vides nettoyés"));

    bool ok = true;
    std::wstring stepError;
    bool changed = false;
    Report(progress, 81, Loc(L"正在清理文件打开方式注册...", L"Removing file association registration...",
                             L"Suppression des associations de fichiers..."));
    const bool previewsRemoved = Vexo::Explorer::unregisterHandlers(
            JoinPath(NormalizeDir(dir), Vexo::Explorer::dllName));
    if (!UnregisterFileAssociations(dir, changed) || !previewsRemoved) {
        if (result.error.empty())
            result.error = Loc(L"无法清理文件关联。", L"Could not clean up file associations.",
                               L"Impossible de nettoyer les associations de fichiers.");
        ok = false;
    } else {
        Report(progress, 84, changed ? Loc(L"已清理文件打开方式注册",
                                           L"File association registration removed",
                                           L"Associations de fichiers supprimées")
                                     : Loc(L"未发现属于本安装的文件打开方式注册",
                                           L"No file association registration belonging to this installation was found",
                                           L"Aucune association de fichiers liée à cette installation n'a été trouvée"));
    }
    Report(progress, 85, Loc(L"正在清理 Vexo 快捷方式...", L"Removing Vexo shortcuts...",
                             L"Suppression des raccourcis Vexo..."));
    const auto registered = ReadInstallInfo();
    RemoveVexoShortcuts(true, true, true, dir);
    const bool ownsEntry = !registered.installLocation.empty() && SamePath(registered.installLocation, dir);
    if (ownsEntry && !RemoveUninstallEntry(stepError)) {
        if (result.error.empty())
            result.error = stepError;
        else
            result.error += L"\n" + stepError;
        ok = false;
    } else if (ownsEntry) {
        Report(progress, 91, Loc(L"卸载注册表信息已移除", L"Uninstall registry entries removed",
                                 L"Entrées de désinstallation supprimées du registre"));
    }
    Report(progress, 92);

    if (DirExists(dir)) {
        SetFileAttributesW(dir.c_str(), FILE_ATTRIBUTE_DIRECTORY);
        RemoveDirectoryW(dir.c_str());
    }
    if (DirExists(dir)) {
        // Leftover third-party files in the install directory are preserved.
        LogLine(L"Install directory is not empty and was kept: " + dir);
        Report(progress, 93, Loc(L"安装目录中仍有不属于 Vexo 的文件，目录已保留",
                                 L"The installation folder still contains files not belonging to Vexo and was kept",
                                 L"Le dossier d'installation contient encore des fichiers n'appartenant pas à Vexo et a été conservé"));
    } else {
        Report(progress, 93, Loc(L"安装目录已删除", L"Installation folder deleted",
                                 L"Dossier d'installation supprimé"));
    }

    if (options.removeUserData) {
        Report(progress, 95, Loc(L"正在删除个人设置、缓存和最近文件记录...",
                                 L"Deleting personal settings, caches and recent-file history...",
                                 L"Suppression des paramètres personnels, des caches et de l'historique des fichiers récents..."));
        PurgeUserData(result);
        if (result.warning.empty())
            Report(progress, 98, Loc(L"已清理个人设置、缓存和最近文件记录",
                                     L"Personal settings, caches and recent-file history deleted",
                                     L"Paramètres personnels, caches et historique des fichiers récents supprimés"));
        else
            Report(progress, -1, result.warning);
    } else {
        Report(progress, 98, Loc(L"未删除个人设置与缓存（未勾选）",
                                 L"Personal settings and caches were not deleted (option not selected)",
                                 L"Paramètres personnels et caches non supprimés (option non cochée)"));
    }
    if (ok)
        Report(progress, 100, std::wstring(L"Vexo ") + kVersion +
                                   Loc(L" 卸载完成。", L" uninstall complete.", L" : désinstallation terminée."));
    else
        Report(progress, 100, Loc(L"卸载过程中有项目未能清理，详情请查看上方日志。",
                                  L"Some items could not be cleaned up during uninstall. See the log above for details.",
                                  L"Certains éléments n'ont pas pu être nettoyés. Consultez le journal ci-dessus pour plus de détails."));

    result.ok = ok;
    LogLine(ok ? L"Uninstall completed successfully" : L"Uninstall failed: " + result.error);
    return result;
}

} // namespace vexo
