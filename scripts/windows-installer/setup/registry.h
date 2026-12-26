#pragma once

#include "common.h"

namespace vexo {

struct RawRegValue {
    std::wstring name;
    DWORD type = 0;
    std::vector<unsigned char> data;
};

struct UninstallEntrySnapshot {
    bool exists = false;
    std::vector<RawRegValue> values;
};

struct InstallInfo {
    bool installed = false;
    std::wstring installLocation;
    std::wstring displayVersion;
};

std::wstring RegGetString(HKEY root, const std::wstring& subkey, const wchar_t* name = nullptr);
DWORD RegGetDword(HKEY root, const std::wstring& subkey, const wchar_t* name, DWORD fallback = 0);
bool RegSetString(HKEY root, const std::wstring& subkey, const wchar_t* name, const std::wstring& value);
bool RegSetDword(HKEY root, const std::wstring& subkey, const wchar_t* name, DWORD value);
bool RegValueExists(HKEY root, const std::wstring& subkey, const wchar_t* name);
bool RegKeyExists(HKEY root, const std::wstring& subkey);
bool RegDeleteValueIfExists(HKEY root, const std::wstring& subkey, const wchar_t* name, bool* changed = nullptr);
bool RegDeleteTreeIfExists(HKEY root, const std::wstring& subkey, bool* changed = nullptr);

InstallInfo ReadInstallInfo();
UninstallEntrySnapshot SnapshotUninstallEntry();
bool RestoreUninstallEntry(const UninstallEntrySnapshot& snapshot);
bool WriteUninstallEntry(const InstallOptions& options, uint64_t installedBytes, std::wstring& error);
bool RemoveUninstallEntry(std::wstring& error);

bool ProgIdOwnedBy(const std::wstring& progId, const std::wstring& installDir);
bool CapabilitiesOwnedBy(const std::wstring& installDir);
bool FileAssociationsOwnedBy(const std::wstring& installDir);
bool RegisterFileAssociations(const std::wstring& installDir, std::wstring& error);
bool UnregisterFileAssociations(const std::wstring& installDir, bool& changed);

bool DesktopShortcutExists();
bool StartMenuShortcutExists();
bool StartMenuUninstallShortcutExists();
void RemoveVexoShortcuts(bool desktop, bool startMenu, bool uninstallLink, const std::wstring& owner = {});
bool CreateVexoShortcuts(const std::wstring& installDir, bool desktop, bool startMenu, std::wstring& error);

} // namespace vexo
