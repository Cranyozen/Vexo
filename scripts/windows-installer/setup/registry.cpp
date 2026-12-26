#include "registry.h"
#include "util.h"

#include <algorithm>
#include <cwchar>

namespace vexo {
namespace {

std::wstring ClassesPath()
{
    return L"Software\\Classes";
}

std::wstring ProgIdCommandKey(const std::wstring& progId)
{
    return ClassesPath() + L"\\" + progId + L"\\shell\\open\\command";
}

std::wstring ProgIdKey(const std::wstring& progId)
{
    return ClassesPath() + L"\\" + progId;
}

std::wstring OpenWithProgIdsKey(const std::wstring& ext)
{
    return ClassesPath() + L"\\" + ext + L"\\OpenWithProgids";
}

std::wstring ExtractCommandExecutable(const std::wstring& command)
{
    std::wstring value = Trim(command);
    if (value.empty())
        return {};
    if (value.front() == L'"') {
        const size_t end = value.find(L'"', 1);
        if (end != std::wstring::npos)
            return value.substr(1, end - 1);
        return value.substr(1);
    }
    const size_t space = value.find_first_of(L" \t");
    return space == std::wstring::npos ? value : value.substr(0, space);
}

std::wstring InstallDateString()
{
    SYSTEMTIME time{};
    GetLocalTime(&time);
    wchar_t buffer[16];
    swprintf(buffer, std::size(buffer), L"%04u%02u%02u", time.wYear, time.wMonth, time.wDay);
    return buffer;
}

bool SetShortcutLink(const std::wstring& lnkPath, const std::wstring& target,
                     const std::wstring& arguments, const std::wstring& workingDir,
                     const std::wstring& description, const std::wstring& iconPath,
                     int iconIndex, std::wstring& error)
{
    IShellLinkW* link = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                  IID_IShellLinkW, reinterpret_cast<void**>(&link));
    if (FAILED(hr) || !link) {
        error = std::wstring(Loc(L"无法创建快捷方式：", L"Could not create the shortcut: ",
                                 L"Impossible de créer le raccourci : ")) + FormatHResult(hr);
        return false;
    }
    IPersistFile* file = nullptr;
    hr = link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file));
    if (SUCCEEDED(hr) && file) {
        link->SetPath(target.c_str());
        link->SetArguments(arguments.c_str());
        link->SetWorkingDirectory(workingDir.c_str());
        link->SetDescription(description.c_str());
        link->SetIconLocation(iconPath.c_str(), iconIndex);
        hr = file->Save(lnkPath.c_str(), TRUE);
    }
    if (file)
        file->Release();
    link->Release();
    if (FAILED(hr)) {
        error = std::wstring(Loc(L"无法保存快捷方式 ", L"Could not save the shortcut ", L"Impossible d'enregistrer le raccourci ")) +
                lnkPath + Loc(L"：", L": ", L" : ") + FormatHResult(hr);
        return false;
    }
    return true;
}

std::wstring StartMenuFolder()
{
    const std::wstring programs = KnownFolder(FOLDERID_Programs);
    return programs.empty() ? std::wstring{} : JoinPath(programs, kAppName);
}

std::wstring DesktopLink()
{
    const std::wstring desktop = KnownFolder(FOLDERID_Desktop);
    return desktop.empty() ? std::wstring{} : JoinPath(desktop, std::wstring(kAppName) + L".lnk");
}

bool ReadRawValues(HKEY root, const std::wstring& subkey, std::vector<RawRegValue>& values)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_READ, &key) != ERROR_SUCCESS)
        return false;
    DWORD index = 0;
    for (;;) {
        std::wstring name(256, L'\0');
        DWORD nameLength = static_cast<DWORD>(name.size());
        DWORD type = 0;
        DWORD dataSize = 0;
        LONG result = RegEnumValueW(key, index, name.data(), &nameLength, nullptr, &type, nullptr, &dataSize);
        if (result == ERROR_MORE_DATA) {
            name.resize(nameLength + 1);
            nameLength = static_cast<DWORD>(name.size());
            result = RegEnumValueW(key, index, name.data(), &nameLength, nullptr, &type, nullptr, &dataSize);
        }
        if (result == ERROR_NO_MORE_ITEMS)
            break;
        if (result != ERROR_SUCCESS) {
            RegCloseKey(key);
            return false;
        }
        RawRegValue value;
        value.name.assign(name.data(), nameLength);
        value.type = type;
        value.data.resize(dataSize);
        if (dataSize > 0) {
            result = RegQueryValueExW(key, value.name.c_str(), nullptr, &type, value.data.data(), &dataSize);
            if (result != ERROR_SUCCESS) {
                RegCloseKey(key);
                return false;
            }
            value.data.resize(dataSize);
        }
        values.push_back(std::move(value));
        ++index;
    }
    RegCloseKey(key);
    return true;
}

} // namespace

std::wstring RegGetString(HKEY root, const std::wstring& subkey, const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return {};
    DWORD type = 0;
    DWORD size = 0;
    LONG result = RegQueryValueExW(key, name, nullptr, &type, nullptr, &size);
    if (result != ERROR_SUCCESS || (type != REG_SZ && type != REG_EXPAND_SZ)) {
        RegCloseKey(key);
        return {};
    }
    std::vector<wchar_t> buffer(size / sizeof(wchar_t) + 2, L'\0');
    DWORD capacity = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
    result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(buffer.data()), &capacity);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS)
        return {};
    buffer.back() = L'\0';
    return std::wstring(buffer.data());
}

DWORD RegGetDword(HKEY root, const std::wstring& subkey, const wchar_t* name, DWORD fallback)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return fallback;
    DWORD value = fallback;
    DWORD type = 0;
    DWORD size = sizeof(value);
    const LONG result = RegQueryValueExW(key, name, nullptr, &type, reinterpret_cast<BYTE*>(&value), &size);
    RegCloseKey(key);
    return result == ERROR_SUCCESS && type == REG_DWORD && size == sizeof(value) ? value : fallback;
}

bool RegSetString(HKEY root, const std::wstring& subkey, const wchar_t* name, const std::wstring& value)
{
    HKEY key = nullptr;
    LONG result = RegCreateKeyExW(root, subkey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                                  KEY_SET_VALUE | KEY_QUERY_VALUE, nullptr, &key, nullptr);
    if (result != ERROR_SUCCESS) {
        LogLine(L"RegCreateKeyEx failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    const DWORD bytes = static_cast<DWORD>((value.size() + 1) * sizeof(wchar_t));
    result = RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE*>(value.c_str()), bytes);
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        LogLine(L"RegSetValueEx failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    return true;
}

bool RegSetDword(HKEY root, const std::wstring& subkey, const wchar_t* name, DWORD value)
{
    HKEY key = nullptr;
    LONG result = RegCreateKeyExW(root, subkey.c_str(), 0, nullptr, REG_OPTION_NON_VOLATILE,
                                  KEY_SET_VALUE, nullptr, &key, nullptr);
    if (result != ERROR_SUCCESS) {
        LogLine(L"RegCreateKeyEx failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    result = RegSetValueExW(key, name, 0, REG_DWORD, reinterpret_cast<const BYTE*>(&value), sizeof(value));
    RegCloseKey(key);
    if (result != ERROR_SUCCESS) {
        LogLine(L"RegSetValueEx failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    return true;
}

bool RegValueExists(HKEY root, const std::wstring& subkey, const wchar_t* name)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    const LONG result = RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    return result == ERROR_SUCCESS;
}

bool RegKeyExists(HKEY root, const std::wstring& subkey)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return false;
    RegCloseKey(key);
    return true;
}

bool RegDeleteValueIfExists(HKEY root, const std::wstring& subkey, const wchar_t* name, bool* changed)
{
    if (changed)
        *changed = false;
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, subkey.c_str(), 0, KEY_SET_VALUE | KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return true;
    const LONG query = RegQueryValueExW(key, name, nullptr, nullptr, nullptr, nullptr);
    if (query != ERROR_SUCCESS) {
        RegCloseKey(key);
        return query == ERROR_FILE_NOT_FOUND;
    }
    const LONG result = RegDeleteValueW(key, name);
    RegCloseKey(key);
    if (result == ERROR_SUCCESS) {
        if (changed)
            *changed = true;
        return true;
    }
    if (result == ERROR_FILE_NOT_FOUND)
        return true;
    LogLine(L"RegDeleteValue failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
    return false;
}

bool RegDeleteTreeIfExists(HKEY root, const std::wstring& subkey, bool* changed)
{
    if (changed)
        *changed = false;
    if (subkey.empty())
        return false;
    if (!RegKeyExists(root, subkey))
        return true;
    LONG result = RegDeleteTreeW(root, subkey.c_str());
    if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND &&
        result != ERROR_PATH_NOT_FOUND) {
        LogLine(L"RegDeleteTree failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    // RegDeleteTreeW removes the contents; remove the key itself as well.
    result = RegDeleteKeyW(root, subkey.c_str());
    if (result != ERROR_SUCCESS && result != ERROR_FILE_NOT_FOUND) {
        LogLine(L"RegDeleteKey failed [" + subkey + L"]: " + FormatWin32Error(static_cast<DWORD>(result)));
        return false;
    }
    if (changed)
        *changed = true;
    return true;
}

InstallInfo ReadInstallInfo()
{
    InstallInfo info;
    info.installed = RegKeyExists(HKCU, kUninstallKey);
    info.installLocation = Trim(RegGetString(HKCU, kUninstallKey, L"InstallLocation"));
    info.displayVersion = Trim(RegGetString(HKCU, kUninstallKey, L"DisplayVersion"));
    return info;
}

UninstallEntrySnapshot SnapshotUninstallEntry()
{
    UninstallEntrySnapshot snapshot;
    snapshot.exists = RegKeyExists(HKCU, kUninstallKey);
    if (snapshot.exists)
        ReadRawValues(HKCU, kUninstallKey, snapshot.values);
    return snapshot;
}

bool RestoreUninstallEntry(const UninstallEntrySnapshot& snapshot)
{
    if (!snapshot.exists) {
        std::wstring ignored;
        return RemoveUninstallEntry(ignored);
    }
    std::wstring ignored;
    if (!RegDeleteTreeIfExists(HKCU, kUninstallKey, nullptr))
        return false;
    HKEY key = nullptr;
    LONG result = RegCreateKeyExW(HKCU, kUninstallKey, 0, nullptr, REG_OPTION_NON_VOLATILE,
                                  KEY_SET_VALUE, nullptr, &key, nullptr);
    if (result != ERROR_SUCCESS)
        return false;
    bool ok = true;
    for (const auto& value : snapshot.values) {
        result = RegSetValueExW(key, value.name.empty() ? nullptr : value.name.c_str(), 0, value.type,
                                value.data.empty() ? nullptr : value.data.data(),
                                static_cast<DWORD>(value.data.size()));
        if (result != ERROR_SUCCESS)
            ok = false;
    }
    RegCloseKey(key);
    return ok;
}

bool WriteUninstallEntry(const InstallOptions& options, uint64_t installedBytes, std::wstring& error)
{
    error.clear();
    RegDeleteTreeIfExists(HKCU, kUninstallKey, nullptr);
    const std::wstring dir = NormalizeDir(options.installDir);
    const std::wstring exe = JoinPath(dir, L"vexo.exe");
    const std::wstring uninstaller = JoinPath(dir, kUninstallExe);
    const uint64_t estimatedKb = (installedBytes + 1023) / 1024;
    const DWORD estimatedSize = estimatedKb > 0xFFFFFFFFull ? 0xFFFFFFFFu : static_cast<DWORD>(estimatedKb);

    bool ok = true;
    auto setString = [&](const wchar_t* name, const std::wstring& value) {
        if (!RegSetString(HKCU, kUninstallKey, name, value)) {
            if (error.empty())
                error = std::wstring(Loc(L"无法写入卸载信息（", L"Could not write uninstall information (",
                                         L"Impossible d'écrire les informations de désinstallation (")) +
                        name + Loc(L"）。", L").", L").");
            ok = false;
        }
    };
    setString(L"DisplayName", kAppName);
    setString(L"DisplayVersion", kVersion);
    setString(L"Publisher", L"Cranyozen");
    setString(L"InstallLocation", dir);
    setString(L"DisplayIcon", QuoteArg(exe) + L",0");
    setString(L"UninstallString", QuoteArg(uninstaller));
    setString(L"QuietUninstallString", QuoteArg(uninstaller) + L" /S");
    setString(L"InstallDate", InstallDateString());
    setString(L"URLInfoAbout", L"https://github.com/Cranyozen/Vexo");
    setString(L"URLUpdateInfo", L"https://github.com/Cranyozen/Vexo/releases");
    setString(L"HelpLink", L"https://github.com/Cranyozen/Vexo/issues");
    setString(L"Language", LanguageCode(GetLanguage()));
    if (!RegSetDword(HKCU, kUninstallKey, L"EstimatedSize", estimatedSize)) {
        if (error.empty())
            error = Loc(L"无法写入卸载信息（EstimatedSize）。",
                        L"Could not write uninstall information (EstimatedSize).",
                        L"Impossible d'écrire les informations de désinstallation (EstimatedSize).");
        ok = false;
    }
    if (!RegSetDword(HKCU, kUninstallKey, L"NoModify", 1) ||
        !RegSetDword(HKCU, kUninstallKey, L"NoRepair", 1)) {
        if (error.empty())
            error = Loc(L"无法写入卸载信息。", L"Could not write uninstall information.",
                        L"Impossible d'écrire les informations de désinstallation.");
        ok = false;
    }
    return ok;
}

bool RemoveUninstallEntry(std::wstring& error)
{
    error.clear();
    if (!RegDeleteTreeIfExists(HKCU, kUninstallKey, nullptr)) {
        error = Loc(L"无法移除“应用和功能”中的卸载条目。",
                    L"Could not remove the uninstall entry from Apps & features.",
                    L"Impossible de supprimer l'entrée de désinstallation de Applications et fonctionnalités.");
        return false;
    }
    // Remove the empty Vexo vendor key if nothing else lives there.
    RegDeleteKeyW(HKCU, L"Software\\Vexo");
    return true;
}

bool ProgIdOwnedBy(const std::wstring& progId, const std::wstring& installDir)
{
    const std::wstring command = RegGetString(HKCU, ProgIdCommandKey(progId));
    const std::wstring executable = ExtractCommandExecutable(command);
    if (executable.empty())
        return false;
    const std::wstring expected = JoinPath(NormalizeDir(installDir), L"vexo.exe");
    return EqualsNoCase(NormalizeDir(executable), expected);
}

bool CapabilitiesOwnedBy(const std::wstring& installDir)
{
    const std::wstring dir = NormalizeDir(installDir);
    if (dir.empty())
        return false;
    const std::wstring icon = RegGetString(HKCU, kCapabilitiesKey, L"ApplicationIcon");
    return !icon.empty() && ContainsNoCase(icon, dir);
}

bool FileAssociationsOwnedBy(const std::wstring& installDir)
{
    if (CapabilitiesOwnedBy(installDir))
        return true;
    if (ProgIdOwnedBy(kLegacyProgId, installDir))
        return true;
    for (const wchar_t* ext : kExtensions) {
        if (ProgIdOwnedBy(std::wstring(kLegacyProgId) + ext, installDir))
            return true;
    }
    return false;
}

bool RegisterFileAssociations(const std::wstring& installDir, std::wstring& error)
{
    error.clear();
    const std::wstring dir = NormalizeDir(installDir);
    const std::wstring exe = JoinPath(dir, L"vexo.exe");
    const std::wstring icon = QuoteArg(exe) + L",0";
    const std::wstring command = QuoteArg(exe) + L" \"%1\"";
    const std::wstring progIdKey = ProgIdKey(kLegacyProgId);
    const std::wstring caps = kCapabilitiesKey;
    bool ok = true;

    auto fail = [&](const std::wstring& text) {
        if (error.empty())
            error = text;
        ok = false;
    };

    if (!RegSetString(HKCU, progIdKey, nullptr, L"Vexo 3D Model"))
        fail(Loc(L"无法注册 Vexo.Model。", L"Could not register Vexo.Model.",
                 L"Impossible d'enregistrer Vexo.Model."));
    if (!RegSetString(HKCU, progIdKey + L"\\DefaultIcon", nullptr, icon))
        fail(Loc(L"无法注册文件图标。", L"Could not register the file icon.",
                 L"Impossible d'enregistrer l'icône de fichier."));
    if (!RegSetString(HKCU, progIdKey + L"\\shell\\open\\command", nullptr, command))
        fail(Loc(L"无法注册打开命令。", L"Could not register the open command.",
                 L"Impossible d'enregistrer la commande d'ouverture."));

    if (!RegSetString(HKCU, caps, L"ApplicationName", kAppName))
        fail(Loc(L"无法写入打开方式能力信息。", L"Could not write the Open-with capabilities.",
                 L"Impossible d'écrire les capacités « Ouvrir avec »."));
    if (!RegSetString(HKCU, caps, L"ApplicationDescription", L"Vexo 3D model viewer"))
        fail(Loc(L"无法写入打开方式能力信息。", L"Could not write the Open-with capabilities.",
                 L"Impossible d'écrire les capacités « Ouvrir avec »."));
    if (!RegSetString(HKCU, caps, L"ApplicationIcon", icon))
        fail(Loc(L"无法写入打开方式图标。", L"Could not write the Open-with icon.",
                 L"Impossible d'écrire l'icône « Ouvrir avec »."));
    if (!RegDeleteTreeIfExists(HKCU, caps + L"\\FileAssociations", nullptr))
        fail(Loc(L"无法更新文件关联列表。", L"Could not update the file association list.",
                 L"Impossible de mettre à jour la liste des associations de fichiers."));

    for (const wchar_t* ext : kExtensions) {
        if (!RegSetString(HKCU, OpenWithProgIdsKey(ext), kLegacyProgId, L""))
            fail(std::wstring(Loc(L"无法注册文件类型 ", L"Could not register the file type ",
                                  L"Impossible d'enregistrer le type de fichier ")) + ext +
                 Loc(L"。", L".", L"."));
        if (!RegSetString(HKCU, caps + L"\\FileAssociations", ext, kLegacyProgId))
            fail(std::wstring(Loc(L"无法注册文件类型 ", L"Could not register the file type ",
                                  L"Impossible d'enregistrer le type de fichier ")) + ext +
                 Loc(L"。", L".", L"."));
    }
    if (!RegSetString(HKCU, kRegisteredApplicationsKey, kAppName, kCapabilitiesKey))
        fail(Loc(L"无法在“默认应用”中注册 Vexo。", L"Could not register Vexo in Default apps.",
                 L"Impossible d'enregistrer Vexo dans les applications par défaut."));

    if (ok)
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok;
}

bool UnregisterFileAssociations(const std::wstring& installDir, bool& changed)
{
    changed = false;
    bool ok = true;
    const bool legacyOwned = ProgIdOwnedBy(kLegacyProgId, installDir);
    bool anyAssociationChanged = false;

    auto deleteValue = [&](const std::wstring& subkey, const wchar_t* name) {
        bool valueChanged = false;
        if (!RegDeleteValueIfExists(HKCU, subkey, name, &valueChanged))
            ok = false;
        anyAssociationChanged = anyAssociationChanged || valueChanged;
    };
    auto deleteTree = [&](const std::wstring& subkey) {
        bool treeChanged = false;
        if (!RegDeleteTreeIfExists(HKCU, subkey, &treeChanged))
            ok = false;
        anyAssociationChanged = anyAssociationChanged || treeChanged;
    };

    // The application can additionally register per-extension ProgIDs such as
    // Vexo.Model.step. Remove every one of them that points at this installation.
    const std::wstring legacyPrefix = std::wstring(kLegacyProgId) + L".";
    HKEY classesKey = nullptr;
    if (RegOpenKeyExW(HKCU, ClassesPath().c_str(), 0, KEY_READ, &classesKey) == ERROR_SUCCESS) {
        DWORD index = 0;
        for (;;) {
            wchar_t name[512];
            DWORD nameLength = static_cast<DWORD>(std::size(name));
            const LONG result = RegEnumKeyExW(classesKey, index++, name, &nameLength, nullptr,
                                              nullptr, nullptr, nullptr);
            if (result == ERROR_NO_MORE_ITEMS)
                break;
            if (result != ERROR_SUCCESS)
                continue;
            const std::wstring progId(name, nameLength);
            if (!StartsWithNoCase(progId, legacyPrefix))
                continue;
            if (!ProgIdOwnedBy(progId, installDir))
                continue;
            const std::wstring ext = progId.substr(std::wstring(kLegacyProgId).size());
            deleteValue(OpenWithProgIdsKey(ext), progId.c_str());
            deleteTree(ProgIdKey(progId));
        }
        RegCloseKey(classesKey);
    }

    for (const wchar_t* ext : kExtensions) {
        const std::wstring modernId = std::wstring(kLegacyProgId) + ext;
        const std::wstring openWith = OpenWithProgIdsKey(ext);
        if (legacyOwned)
            deleteValue(openWith, kLegacyProgId);
        if (!RegKeyExists(HKCU, ProgIdKey(modernId)))
            deleteValue(openWith, modernId.c_str());
    }
    if (legacyOwned)
        deleteTree(ProgIdKey(kLegacyProgId));

    if (CapabilitiesOwnedBy(installDir)) {
        const std::wstring registered = RegGetString(HKCU, kRegisteredApplicationsKey, kAppName);
        if (EqualsNoCase(Trim(registered), kCapabilitiesKey))
            deleteValue(kRegisteredApplicationsKey, kAppName);
        deleteTree(kCapabilitiesKey);
        const bool vendorChanged = RegKeyExists(HKCU, L"Software\\Vexo");
        RegDeleteKeyW(HKCU, L"Software\\Vexo");
        if (vendorChanged)
            anyAssociationChanged = true;
    }

    if (anyAssociationChanged)
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    changed = anyAssociationChanged;
    return ok;
}

bool DesktopShortcutExists()
{
    const std::wstring link = DesktopLink();
    return !link.empty() && FileExists(link);
}

bool StartMenuShortcutExists()
{
    const std::wstring folder = StartMenuFolder();
    return !folder.empty() && FileExists(JoinPath(folder, std::wstring(kAppName) + L".lnk"));
}

static const wchar_t* kUninstallLinkNames[] = {
    L"卸载 Vexo.lnk", L"Uninstall Vexo.lnk", L"Désinstaller Vexo.lnk"
};

std::wstring CurrentUninstallLinkName()
{
    switch (GetLanguage()) {
    case UiLanguage::Chinese: return kUninstallLinkNames[0];
    case UiLanguage::French: return kUninstallLinkNames[2];
    case UiLanguage::English:
    default: return kUninstallLinkNames[1];
    }
}

bool StartMenuUninstallShortcutExists()
{
    const std::wstring folder = StartMenuFolder();
    if (folder.empty())
        return false;
    for (const wchar_t* name : kUninstallLinkNames) {
        if (FileExists(JoinPath(folder, name)))
            return true;
    }
    return false;
}

bool DeleteFileWithRetry(const std::wstring& path)
{
    for (int attempt = 0; attempt < 12; ++attempt) {
        SetFileAttributesW(path.c_str(), FILE_ATTRIBUTE_NORMAL);
        if (DeleteFileW(path.c_str()))
            return true;
        const DWORD error = GetLastError();
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
            return true;
        if (attempt == 11) {
            LogLine(L"Could not remove shortcut " + path + L": " + FormatWin32Error(error));
            ScheduleDeleteOnReboot(path);
            return false;
        }
        Sleep(80);
    }
    return false;
}

static bool ShortcutTargets(const std::wstring& path, const std::wstring& target)
{
    IShellLinkW* link = nullptr;
    if (FAILED(CoCreateInstance(CLSID_ShellLink, nullptr, CLSCTX_INPROC_SERVER,
                                IID_IShellLinkW, reinterpret_cast<void**>(&link))))
        return false;
    IPersistFile* file = nullptr;
    wchar_t actual[32768]{};
    if (SUCCEEDED(link->QueryInterface(IID_IPersistFile, reinterpret_cast<void**>(&file)))) {
        if (SUCCEEDED(file->Load(path.c_str(), STGM_READ)) &&
            link->GetPath(actual, static_cast<int>(std::size(actual)), nullptr, SLGP_RAWPATH) != S_OK)
            actual[0] = 0;
        file->Release();
    }
    link->Release();
    return actual[0] && SamePath(actual, target);
}

void RemoveVexoShortcuts(bool desktop, bool startMenu, bool uninstallLink, const std::wstring& owner)
{
    const HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    auto removeOwned = [&](const std::wstring& link, const wchar_t* exe) {
        if (!link.empty() && FileExists(link) &&
            (owner.empty() || ShortcutTargets(link, JoinPath(owner, exe))))
            DeleteFileWithRetry(link);
    };
    if (desktop) {
        removeOwned(DesktopLink(), L"vexo.exe");
    }
    const std::wstring folder = StartMenuFolder();
    if (!folder.empty()) {
        if (startMenu) {
            const std::wstring link = JoinPath(folder, std::wstring(kAppName) + L".lnk");
            removeOwned(link, L"vexo.exe");
        }
        if (uninstallLink) {
            for (const wchar_t* name : kUninstallLinkNames) {
                const std::wstring link = JoinPath(folder, name);
                removeOwned(link, kUninstallExe);
            }
        }
        for (int attempt = 0; attempt < 12; ++attempt) {
            if (RemoveDirectoryW(folder.c_str()))
                break;
            const DWORD error = GetLastError();
            if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND)
                break;
            if (attempt == 11) {
                LogLine(L"Could not remove Start Menu folder " + folder + L": " + FormatWin32Error(error));
                break;
            }
            Sleep(80);
        }
    }
    if (SUCCEEDED(init))
        CoUninitialize();
}

bool CreateVexoShortcuts(const std::wstring& installDir, bool desktop, bool startMenu, std::wstring& error)
{
    error.clear();
    const std::wstring dir = NormalizeDir(installDir);
    const std::wstring exe = JoinPath(dir, L"vexo.exe");
    const std::wstring uninstaller = JoinPath(dir, kUninstallExe);

    RemoveVexoShortcuts(true, true, true);
    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
    const bool needUninit = SUCCEEDED(coInit);
    bool ok = true;

    const std::wstring description = Loc(L"Vexo 3D 模型查看与转换", L"Vexo 3D model viewer and converter",
                                        L"Visionneuse et convertisseur 3D Vexo");
    if (desktop) {
        const std::wstring link = DesktopLink();
        if (link.empty() || !SetShortcutLink(link, exe, L"", dir, description, exe, 0, error)) {
            if (error.empty())
                error = Loc(L"无法定位桌面文件夹。", L"Could not locate the Desktop folder.",
                            L"Impossible de localiser le dossier Bureau.");
            ok = false;
        }
    }
    if (ok && startMenu) {
        const std::wstring folder = StartMenuFolder();
        if (folder.empty()) {
            error = Loc(L"无法定位开始菜单文件夹。", L"Could not locate the Start Menu folder.",
                        L"Impossible de localiser le dossier du menu Démarrer.");
            ok = false;
        } else if (!CreateDirectoryW(folder.c_str(), nullptr) && GetLastError() != ERROR_ALREADY_EXISTS) {
            error = std::wstring(Loc(L"无法创建开始菜单文件夹：", L"Could not create the Start Menu folder: ",
                                     L"Impossible de créer le dossier du menu Démarrer : ")) +
                    FormatWin32Error(GetLastError());
            ok = false;
        } else {
            if (!SetShortcutLink(JoinPath(folder, std::wstring(kAppName) + L".lnk"),
                                 exe, L"", dir, description, exe, 0, error)) {
                ok = false;
            }
            if (ok && !SetShortcutLink(JoinPath(folder, CurrentUninstallLinkName()),
                                       uninstaller, L"", dir,
                                       Loc(L"卸载 Vexo", L"Uninstall Vexo", L"Désinstaller Vexo"),
                                       uninstaller, 0, error)) {
                ok = false;
            }
        }
    }

    if (needUninit)
        CoUninitialize();
    if (!ok)
        RemoveVexoShortcuts(desktop, startMenu, startMenu);
    return ok;
}

} // namespace vexo
