#include "util.h"

#include <tlhelp32.h>

#include <algorithm>
#include <cwctype>
#include <cstdio>
#include <vector>

namespace vexo {
namespace {

UiLanguage g_language = UiLanguage::English;

std::wstring ToUpperAscii(std::wstring text)
{
    for (auto& ch : text) {
        if (ch >= L'a' && ch <= L'z')
            ch = static_cast<wchar_t>(ch - L'a' + L'A');
    }
    return text;
}

bool IsForbiddenPathChar(wchar_t ch)
{
    return ch < 32 || ch == L'<' || ch == L'>' || ch == L'"' || ch == L'|' ||
           ch == L'?' || ch == L'*';
}

bool IsReservedDeviceName(const std::wstring& component)
{
    const size_t dot = component.find(L'.');
    const std::wstring base = ToUpperAscii(component.substr(0, dot));
    if (base == L"CON" || base == L"PRN" || base == L"AUX" || base == L"NUL")
        return true;
    if (base.size() == 4 && (base.rfind(L"COM", 0) == 0 || base.rfind(L"LPT", 0) == 0)) {
        return base[3] >= L'1' && base[3] <= L'9';
    }
    return false;
}

std::wstring g_logPath;

DWORD FindProcessImagePath(DWORD pid, std::wstring& imagePath)
{
    HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!process)
        return GetLastError();
    wchar_t buffer[32768];
    DWORD size = static_cast<DWORD>(std::size(buffer));
    const BOOL ok = QueryFullProcessImageNameW(process, 0, buffer, &size);
    const DWORD error = ok ? ERROR_SUCCESS : GetLastError();
    CloseHandle(process);
    if (ok)
        imagePath.assign(buffer, size);
    return error;
}

} // namespace

void SetLanguage(UiLanguage language)
{
    g_language = language;
}

UiLanguage GetLanguage()
{
    return g_language;
}

const wchar_t* Loc(const wchar_t* zh, const wchar_t* en, const wchar_t* fr)
{
    switch (g_language) {
    case UiLanguage::Chinese: return zh;
    case UiLanguage::French: return fr;
    case UiLanguage::English:
    default: return en;
    }
}

const wchar_t* LanguageName(UiLanguage language)
{
    switch (language) {
    case UiLanguage::Chinese: return L"简体中文";
    case UiLanguage::French: return L"Français";
    case UiLanguage::English:
    default: return L"English";
    }
}

const wchar_t* LanguageCode(UiLanguage language)
{
    switch (language) {
    case UiLanguage::Chinese: return L"zh";
    case UiLanguage::French: return L"fr";
    case UiLanguage::English:
    default: return L"en";
    }
}

UiLanguage DetectSystemLanguage()
{
    switch (PRIMARYLANGID(GetUserDefaultUILanguage())) {
    case LANG_CHINESE: return UiLanguage::Chinese;
    case LANG_FRENCH: return UiLanguage::French;
    default: return UiLanguage::English;
    }
}

bool ParseLanguage(const std::wstring& text, UiLanguage& language)
{
    std::wstring value = text;
    for (auto& ch : value) {
        if (ch >= L'a' && ch <= L'z')
            ch = static_cast<wchar_t>(ch - L'a' + L'A');
    }
    if (value == L"ZH" || value == L"ZH-CN" || value == L"ZH-HANS" || value == L"CHINESE") {
        language = UiLanguage::Chinese;
        return true;
    }
    if (value == L"EN" || value == L"EN-US" || value == L"EN-GB" || value == L"ENGLISH") {
        language = UiLanguage::English;
        return true;
    }
    if (value == L"FR" || value == L"FR-FR" || value == L"FRENCH" || value == L"FRANCAIS" ||
        value == L"FRANÇAIS") {
        language = UiLanguage::French;
        return true;
    }
    return false;
}

int LanguageIndex(UiLanguage language)
{
    switch (language) {
    case UiLanguage::Chinese: return 0;
    case UiLanguage::French: return 2;
    case UiLanguage::English:
    default: return 1;
    }
}

std::wstring Trim(const std::wstring& text)
{
    size_t first = 0;
    while (first < text.size() && std::iswspace(text[first]))
        ++first;
    size_t last = text.size();
    while (last > first && std::iswspace(text[last - 1]))
        --last;
    return text.substr(first, last - first);
}

bool EqualsNoCase(const std::wstring& a, const std::wstring& b)
{
    return a.size() == b.size() && _wcsnicmp(a.c_str(), b.c_str(), a.size()) == 0;
}

bool StartsWithNoCase(const std::wstring& text, const std::wstring& prefix)
{
    if (prefix.size() > text.size())
        return false;
    return _wcsnicmp(text.c_str(), prefix.c_str(), prefix.size()) == 0;
}

bool ContainsNoCase(const std::wstring& text, const std::wstring& needle)
{
    if (needle.empty())
        return true;
    return text.size() >= needle.size() &&
           StrStrIW(text.c_str(), needle.c_str()) != nullptr;
}

std::wstring ModulePath()
{
    std::vector<wchar_t> buffer(512);
    for (;;) {
        const DWORD written = GetModuleFileNameW(nullptr, buffer.data(), static_cast<DWORD>(buffer.size()));
        if (written == 0)
            return {};
        if (written < buffer.size() - 1) {
            buffer.resize(written + 1);
            return std::wstring(buffer.data(), written);
        }
        buffer.resize(buffer.size() * 2);
    }
}

std::wstring ModuleDir()
{
    const std::wstring module = ModulePath();
    const size_t slash = module.find_last_of(L"\\/");
    return slash == std::wstring::npos ? std::wstring{} : module.substr(0, slash);
}

std::wstring KnownFolder(const KNOWNFOLDERID& id)
{
    PWSTR raw = nullptr;
    const HRESULT hr = SHGetKnownFolderPath(id, KF_FLAG_DEFAULT, nullptr, &raw);
    if (FAILED(hr) || !raw)
        return {};
    std::wstring result(raw);
    CoTaskMemFree(raw);
    return result;
}

std::wstring DefaultInstallDir()
{
    std::wstring local = KnownFolder(FOLDERID_LocalAppData);
    if (local.empty()) {
        wchar_t buffer[32768];
        const DWORD length = GetEnvironmentVariableW(L"LOCALAPPDATA", buffer, static_cast<DWORD>(std::size(buffer)));
        if (length > 0 && length < std::size(buffer))
            local.assign(buffer, length);
    }
    if (local.empty())
        return {};
    return JoinPath(JoinPath(local, L"Programs"), kAppName);
}

std::wstring GetTempDir()
{
    std::vector<wchar_t> buffer(512);
    DWORD length = 0;
    for (;;) {
        length = GetTempPathW(static_cast<DWORD>(buffer.size()), buffer.data());
        if (length == 0)
            return {};
        if (length < buffer.size())
            break;
        buffer.resize(length + 1);
    }
    std::wstring result(buffer.data(), length);
    while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/'))
        result.pop_back();
    return result;
}

std::wstring JoinPath(const std::wstring& base, const std::wstring& leaf)
{
    if (base.empty())
        return leaf;
    if (leaf.empty())
        return base;
    std::wstring result = base;
    if (result.back() != L'\\' && result.back() != L'/')
        result.push_back(L'\\');
    size_t start = 0;
    while (start < leaf.size() && (leaf[start] == L'\\' || leaf[start] == L'/'))
        ++start;
    result.append(leaf, start, std::wstring::npos);
    return result;
}

std::wstring QuoteArg(const std::wstring& arg)
{
    return L"\"" + arg + L"\"";
}

std::wstring NormalizeDir(const std::wstring& path)
{
    std::wstring result = Trim(path);
    while (result.size() > 3 && (result.back() == L'\\' || result.back() == L'/'))
        result.pop_back();
    return result;
}

bool SamePath(const std::wstring& a, const std::wstring& b)
{
    return EqualsNoCase(NormalizeDir(a), NormalizeDir(b));
}

bool FileExists(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && !(attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool DirExists(const std::wstring& path)
{
    const DWORD attributes = GetFileAttributesW(path.c_str());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY);
}

bool IsDirEmpty(const std::wstring& path)
{
    if (!DirExists(path))
        return true;
    WIN32_FIND_DATAW data{};
    const std::wstring pattern = JoinPath(path, L"*");
    HANDLE find = FindFirstFileW(pattern.c_str(), &data);
    if (find == INVALID_HANDLE_VALUE)
        return true;
    bool empty = true;
    do {
        if (wcscmp(data.cFileName, L".") != 0 && wcscmp(data.cFileName, L"..") != 0) {
            empty = false;
            break;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return empty;
}

bool IsVexoInstallDir(const std::wstring& path)
{
    return DirExists(path) && FileExists(JoinPath(path, L"vexo.exe"));
}

bool NormalizeInstallPath(const std::wstring& input, std::wstring& output, std::wstring& error)
{
    output.clear();
    error.clear();

    std::wstring value = Trim(input);
    if (value.size() >= 2 && value.front() == L'"' && value.back() == L'"')
        value = Trim(value.substr(1, value.size() - 2));
    if (value.empty()) {
        error = Loc(L"请输入安装位置。", L"Enter an installation location.",
                    L"Saisissez un dossier d'installation.");
        return false;
    }
    if (value.find(L'"') != std::wstring::npos) {
        error = Loc(L"安装路径不能包含引号。", L"The install path cannot contain quotation marks.",
                    L"Le chemin d'installation ne peut pas contenir de guillemets.");
        return false;
    }

    const DWORD expandedLength = ExpandEnvironmentStringsW(value.c_str(), nullptr, 0);
    if (expandedLength == 0) {
        error = std::wstring(Loc(L"无法解析安装路径：", L"Could not resolve the install path: ",
                                 L"Impossible de résoudre le chemin d'installation : ")) +
                FormatWin32Error(GetLastError());
        return false;
    }
    std::vector<wchar_t> expanded(expandedLength);
    if (ExpandEnvironmentStringsW(value.c_str(), expanded.data(), expandedLength) == 0) {
        error = std::wstring(Loc(L"无法解析安装路径：", L"Could not resolve the install path: ",
                                 L"Impossible de résoudre le chemin d'installation : ")) +
                FormatWin32Error(GetLastError());
        return false;
    }
    value = Trim(expanded.data());
    if (value.empty()) {
        error = Loc(L"请输入安装位置。", L"Enter an installation location.",
                    L"Saisissez un dossier d'installation.");
        return false;
    }
    for (auto& ch : value) {
        if (ch == L'/')
            ch = L'\\';
    }

    if (StartsWithNoCase(value, L"\\\\?\\") || StartsWithNoCase(value, L"\\\\.\\")) {
        error = Loc(L"安装路径不能使用设备路径前缀。", L"The install path cannot use a device path prefix.",
                    L"Le chemin d'installation ne peut pas utiliser de préfixe de périphérique.");
        return false;
    }
    const bool driveAbsolute = value.size() >= 3 && std::iswalpha(value[0]) && value[1] == L':' &&
                               value[2] == L'\\';
    const bool unc = value.size() >= 3 && value[0] == L'\\' && value[1] == L'\\';
    if (!driveAbsolute && !unc) {
        error = Loc(L"请输入完整的绝对路径，例如 C:\\Users\\你的用户名\\AppData\\Local\\Programs\\Vexo。",
                    L"Enter a full absolute path, for example C:\\Users\\YourName\\AppData\\Local\\Programs\\Vexo.",
                    L"Saisissez un chemin absolu complet, par exemple C:\\Users\\YourName\\AppData\\Local\\Programs\\Vexo.");
        return false;
    }
    for (size_t i = 0; i < value.size(); ++i) {
        const wchar_t ch = value[i];
        if (IsForbiddenPathChar(ch)) {
            error = Loc(L"安装路径包含无效字符。", L"The install path contains invalid characters.",
                        L"Le chemin d'installation contient des caractères non valides.");
            return false;
        }
        if (ch == L':' && !(driveAbsolute && i == 1)) {
            error = Loc(L"安装路径包含无效的冒号。", L"The install path contains an invalid colon.",
                        L"Le chemin d'installation contient un deux-points non valide.");
            return false;
        }
    }

    std::wstring full;
    for (size_t capacity = 512; ; capacity *= 2) {
        full.assign(capacity, L'\0');
        const DWORD length = GetFullPathNameW(value.c_str(), static_cast<DWORD>(full.size()), full.data(), nullptr);
        if (length == 0) {
            error = std::wstring(Loc(L"无法解析安装路径：", L"Could not resolve the install path: ",
                                     L"Impossible de résoudre le chemin d'installation : ")) +
                    FormatWin32Error(GetLastError());
            return false;
        }
        if (length < full.size()) {
            full.resize(length);
            break;
        }
        if (capacity >= 32768) {
            error = Loc(L"安装路径过长。", L"The install path is too long.", L"Le chemin d'installation est trop long.");
            return false;
        }
    }

    LPWSTR rest = PathSkipRootW(full.data());
    if (!rest || !*rest) {
        error = Loc(L"不能直接安装到磁盘或共享的根目录，请指定一个子文件夹。",
                    L"Vexo cannot be installed directly into a drive or share root. Choose a subfolder.",
                    L"Vexo ne peut pas être installé directement à la racine d'un lecteur ou d'un partage. Choisissez un sous-dossier.");
        return false;
    }
    size_t restOffset = static_cast<size_t>(rest - full.data());

    while (full.size() > 3 && full.back() == L'\\')
        full.pop_back();
    if (restOffset > full.size())
        restOffset = full.size();

    const std::wstring tail = full.substr(restOffset);
    size_t position = 0;
    while (position < tail.size()) {
        size_t end = tail.find(L'\\', position);
        if (end == std::wstring::npos)
            end = tail.size();
        const std::wstring component = tail.substr(position, end - position);
        position = end + 1;
        if (component.empty() || component == L".")
            continue;
        if (component == L"..") {
            error = Loc(L"安装路径不能包含“..”。", L"The install path cannot contain \"..\".",
                        L"Le chemin d'installation ne peut pas contenir « .. ».");
            return false;
        }
        if (component.back() == L'.' || component.back() == L' ') {
            error = Loc(L"安装路径中的文件夹名称不能以句点或空格结尾。",
                        L"Folder names in the install path cannot end with a period or space.",
                        L"Les noms de dossier du chemin d'installation ne peuvent pas se terminer par un point ou une espace.");
            return false;
        }
        if (IsReservedDeviceName(component)) {
            error = std::wstring(Loc(L"安装路径包含 Windows 保留的设备名称：",
                                     L"The install path contains a reserved Windows device name: ",
                                     L"Le chemin d'installation contient un nom de périphérique Windows réservé : ")) +
                    component;
            return false;
        }
    }

    if (full.size() > 230) {
        error = Loc(L"安装路径过长，请选择较短的路径（不超过 230 个字符）。",
                    L"The install path is too long. Choose a shorter path (at most 230 characters).",
                    L"Le chemin d'installation est trop long. Choisissez un chemin plus court (230 caractères maximum).");
        return false;
    }

    output = full;
    return true;
}

std::wstring FormatWin32Error(DWORD code)
{
    if (code == ERROR_SUCCESS)
        return Loc(L"操作成功", L"Success", L"Opération réussie");
    LPWSTR raw = nullptr;
    const DWORD flags = FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM |
                        FORMAT_MESSAGE_IGNORE_INSERTS;
    const DWORD length = FormatMessageW(flags, nullptr, code, 0, reinterpret_cast<LPWSTR>(&raw), 0, nullptr);
    std::wstring result;
    if (length && raw) {
        result.assign(raw, length);
        LocalFree(raw);
        result = Trim(result);
    }
    if (result.empty()) {
        wchar_t buffer[64];
        swprintf(buffer, std::size(buffer), Loc(L"错误代码 %lu", L"error code %lu", L"code d'erreur %lu"),
                 static_cast<unsigned long>(code));
        result = buffer;
    }
    return result;
}

std::wstring FormatHResult(HRESULT hr)
{
    wchar_t prefix[32];
    swprintf(prefix, std::size(prefix), L"0x%08X", static_cast<unsigned int>(hr));
    const DWORD code = static_cast<DWORD>(hr & 0xFFFF);
    if (code != 0)
        return std::wstring(prefix) + Loc(L"（", L" (", L" (") + FormatWin32Error(code) +
               Loc(L"）", L")", L")");
    return prefix;
}

std::wstring Timestamp()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t buffer[32];
    swprintf(buffer, std::size(buffer), L"%04u-%02u-%02u %02u:%02u:%02u",
             time.wYear, time.wMonth, time.wDay, time.wHour, time.wMinute, time.wSecond);
    return buffer;
}

void LogInit(const std::wstring& path)
{
    g_logPath = path;
    if (g_logPath.empty())
        return;
    LogLine(L"Vexo Setup " + std::wstring(kVersion) + L" started");
}

void LogLine(const std::wstring& text)
{
    if (g_logPath.empty())
        return;
    const std::wstring line = Timestamp() + L" " + text + L"\r\n";
    const int bytes = WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
                                          nullptr, 0, nullptr, nullptr);
    if (bytes <= 0)
        return;
    std::string utf8(static_cast<size_t>(bytes), '\0');
    WideCharToMultiByte(CP_UTF8, 0, line.c_str(), static_cast<int>(line.size()),
                        utf8.data(), bytes, nullptr, nullptr);
    HANDLE file = CreateFileW(g_logPath.c_str(), FILE_APPEND_DATA,
                              FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;
    SetFilePointer(file, 0, nullptr, FILE_END);
    DWORD written = 0;
    WriteFile(file, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
    CloseHandle(file);
}

std::vector<DWORD> FindRunningProcessesInDir(const std::wstring& dir)
{
    std::vector<DWORD> result;
    if (dir.empty())
        return result;
    const std::wstring prefix = NormalizeDir(dir) + L"\\";
    const DWORD self = GetCurrentProcessId();
    HANDLE snapshot = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snapshot == INVALID_HANDLE_VALUE)
        return result;

    PROCESSENTRY32W entry{};
    entry.dwSize = sizeof(entry);
    if (Process32FirstW(snapshot, &entry)) {
        do {
            if (entry.th32ProcessID == self || entry.th32ProcessID == 0)
                continue;
            if (_wcsicmp(entry.szExeFile, L"vexo.exe") != 0 &&
                _wcsicmp(entry.szExeFile, L"vexo-conv.exe") != 0) {
                continue;
            }
            std::wstring image;
            const DWORD error = FindProcessImagePath(entry.th32ProcessID, image);
            if (error == ERROR_SUCCESS) {
                if (StartsWithNoCase(image, prefix))
                    result.push_back(entry.th32ProcessID);
            } else if (error == ERROR_ACCESS_DENIED) {
                // A protected process with the Vexo name may still be holding files.
                result.push_back(entry.th32ProcessID);
            }
        } while (Process32NextW(snapshot, &entry));
    }
    CloseHandle(snapshot);
    return result;
}

bool TerminateProcesses(const std::vector<DWORD>& pids)
{
    for (DWORD pid : pids) {
        HANDLE process = OpenProcess(PROCESS_TERMINATE | SYNCHRONIZE | PROCESS_QUERY_LIMITED_INFORMATION,
                                     FALSE, pid);
        if (!process)
            continue;
        TerminateProcess(process, 1);
        WaitForSingleObject(process, 5000);
        CloseHandle(process);
    }
    return true;
}

bool LaunchProcess(const std::wstring& exe, const std::wstring& arguments, const std::wstring& workingDir)
{
    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_FLAG_NO_UI;
    info.lpFile = exe.c_str();
    info.lpParameters = arguments.empty() ? nullptr : arguments.c_str();
    info.lpDirectory = workingDir.empty() ? nullptr : workingDir.c_str();
    info.nShow = SW_SHOWNORMAL;
    if (!ShellExecuteExW(&info)) {
        LogLine(L"Launch failed: " + exe + L" " + FormatWin32Error(GetLastError()));
        return false;
    }
    if (info.hProcess)
        CloseHandle(info.hProcess);
    return true;
}

void ScheduleDeleteOnReboot(const std::wstring& path)
{
    MoveFileExW(path.c_str(), nullptr, MOVEFILE_DELAY_UNTIL_REBOOT);
}

void ScheduleSelfDelete(const std::wstring& exePath)
{
    if (exePath.empty())
        return;
    // Fallback for locked or unwritable temp files.
    ScheduleDeleteOnReboot(exePath);

    wchar_t comspec[32768];
    DWORD length = GetEnvironmentVariableW(L"ComSpec", comspec, static_cast<DWORD>(std::size(comspec)));
    std::wstring command = (length > 0 && length < std::size(comspec))
                               ? std::wstring(comspec, length)
                               : ([] {
                                     wchar_t dir[MAX_PATH];
                                     const UINT n = GetSystemDirectoryW(dir, MAX_PATH);
                                     return n > 0 && n < MAX_PATH
                                                ? std::wstring(dir, n) + L"\\cmd.exe"
                                                : std::wstring(L"cmd.exe");
                                 })();
    // cmd /s strips the outer quotes. ping gives this process time to exit,
    // then the temporary copy removes itself without leaving a console window.
    std::wstring line = QuoteArg(command) +
                        L" /d /s /c \"ping 127.0.0.1 -n 2 >nul & del /f /q \"" + exePath + L"\"\"";
    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    PROCESS_INFORMATION process{};
    if (CreateProcessW(nullptr, line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                       nullptr, nullptr, &startup, &process)) {
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
    }
}

bool ReadEmbeddedResource(int id, std::vector<unsigned char>& data)
{
    data.clear();
    const HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!resource)
        return false;
    const DWORD size = SizeofResource(nullptr, resource);
    const HGLOBAL loaded = LoadResource(nullptr, resource);
    const void* bytes = loaded ? LockResource(loaded) : nullptr;
    if (!bytes || size == 0)
        return false;
    const auto* begin = static_cast<const unsigned char*>(bytes);
    data.assign(begin, begin + size);
    return true;
}

bool WriteAllBytes(const std::wstring& path, const void* data, size_t size)
{
    HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return false;
    DWORD written = 0;
    const BOOL ok = WriteFile(file, data, static_cast<DWORD>(size), &written, nullptr);
    CloseHandle(file);
    return ok && written == size;
}

} // namespace vexo
