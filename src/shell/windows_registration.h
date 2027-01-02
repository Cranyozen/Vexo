// SPDX-License-Identifier: BSD-2-Clause
#pragma once

#include <windows.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <string>
#include <vector>

namespace Vexo::Explorer {

inline constexpr wchar_t dllName[] = L"vexo-preview.dll";
inline constexpr wchar_t previewList[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\PreviewHandlers";

struct Handler {
    const wchar_t* id;
    const wchar_t* slot;
    const wchar_t* description;
    bool pane;

    std::wstring classKey() const { return std::wstring(L"Software\\Classes\\CLSID\\") + id; }
    std::wstring serverKey() const { return classKey() + L"\\InprocServer32"; }
    std::wstring binding(const std::wstring& ext) const { return ext + L"\\shellex\\" + slot; }
};

#define VEXO_THUMBNAIL_GUID "CC97A45A-72FE-4010-ACF9-8B8A4F108673"
#define VEXO_PREVIEW_GUID "E61EB552-4C14-4B43-8551-89F503323555"

inline constexpr Handler thumbnail = {
    L"{" VEXO_THUMBNAIL_GUID L"}", L"{E357FCCD-A995-4576-B01F-234630154E96}",
    L"Vexo Model Thumbnail Provider", false
};
inline constexpr Handler preview = {
    L"{" VEXO_PREVIEW_GUID L"}", L"{8895B1C6-B41F-4C1C-A562-0D564250836F}",
    L"Vexo Model Preview Handler", true
};

inline std::wstring readString(HKEY root, const std::wstring& key)
{
    DWORD size = 0;
    if (RegGetValueW(root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, nullptr, &size)
            != ERROR_SUCCESS || !size || size > 65536)
        return {};
    std::wstring value(size / sizeof(wchar_t), L'\0');
    if (RegGetValueW(root, key.c_str(), nullptr, RRF_RT_REG_SZ, nullptr, value.data(), &size)
            != ERROR_SUCCESS)
        return {};
    value.resize(wcslen(value.c_str()));
    return value;
}

inline bool owns(const Handler& handler, const std::wstring& dll)
{
    return !dll.empty() && _wcsicmp(readString(HKEY_CURRENT_USER, handler.serverKey()).c_str(),
                                    dll.c_str()) == 0;
}

inline void removeEmptyKey(HKEY root, const std::wstring& path)
{
    HKEY key = nullptr;
    if (RegOpenKeyExW(root, path.c_str(), 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS)
        return;
    DWORD values = 0;
    const auto status = RegQueryInfoKeyW(key, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr,
                                         &values, nullptr, nullptr, nullptr, nullptr);
    RegCloseKey(key);
    // RegDeleteKeyW refuses keys with subkeys, but would delete named values.
    if (status == ERROR_SUCCESS && !values)
        RegDeleteKeyW(root, path.c_str());
}

// Used by both the preferences page and uninstall.exe. A different Vexo
// installation or another provider may have taken over since registration.
inline bool unregisterHandlers(const std::wstring& dll)
{
    bool ok = true;
    bool changed = false;
    for (const Handler& handler : {thumbnail, preview}) {
        if (!owns(handler, dll))
            continue;
        changed = true;
        HKEY classes = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Classes", 0,
                          KEY_ENUMERATE_SUB_KEYS, &classes) != ERROR_SUCCESS)
            return false;
        // Reader support can change between builds. Discover actual bindings.
        for (DWORD i = 0; ; ++i) {
            wchar_t name[256];
            DWORD length = ARRAYSIZE(name);
            const auto status = RegEnumKeyExW(classes, i, name, &length, nullptr, nullptr, nullptr, nullptr);
            if (status == ERROR_NO_MORE_ITEMS)
                break;
            if (status != ERROR_SUCCESS) {
                ok = false;
                break;
            }
            if (name[0] != L'.')
                continue;
            const auto key = handler.binding(name);
            if (_wcsicmp(readString(classes, key).c_str(), handler.id) == 0) {
                if (RegDeleteKeyValueW(classes, key.c_str(), nullptr) != ERROR_SUCCESS)
                    ok = false;
                else {
                    removeEmptyKey(classes, key);
                    removeEmptyKey(classes, std::wstring(name) + L"\\shellex");
                }
            }
        }
        RegCloseKey(classes);
        if (ok && handler.pane) {
            const auto status = RegDeleteKeyValueW(HKEY_CURRENT_USER, previewList, handler.id);
            ok = status == ERROR_SUCCESS || status == ERROR_FILE_NOT_FOUND;
        }
        if (ok)
            ok = RegDeleteTreeW(HKEY_CURRENT_USER, handler.classKey().c_str()) == ERROR_SUCCESS;
    }
    if (changed)
        SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return ok;
}

inline bool available(const Handler& handler, const std::wstring& ext)
{
    auto other = [&](const std::wstring& value) {
        return !value.empty() && _wcsicmp(value.c_str(), handler.id) != 0;
    };
    const auto key = handler.binding(ext);
    if (other(readString(HKEY_CLASSES_ROOT, key))
            || other(readString(HKEY_CLASSES_ROOT, L"SystemFileAssociations\\" + key)))
        return false;
    // Include the user's chosen ProgID, even when it is not the extension's default.
    wchar_t provider[256]{};
    DWORD length = ARRAYSIZE(provider);
    return AssocQueryStringW(ASSOCF_NONE, ASSOCSTR_SHELLEXTENSION, ext.c_str(), handler.slot,
                             provider, &length) != S_OK || !other(provider);
}

inline bool registerHandlers(const std::wstring& dll, const std::vector<std::wstring>& extensions,
                             int* thumbnailCount, int* previewCount)
{
    *thumbnailCount = *previewCount = 0;
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES)
        return false;
    auto write = [](const std::wstring& key, const wchar_t* name, const std::wstring& value) {
        return RegSetKeyValueW(HKEY_CURRENT_USER, key.c_str(), name, REG_SZ, value.c_str(),
                               DWORD((value.size() + 1) * sizeof(wchar_t))) == ERROR_SUCCESS;
    };
    auto rollback = [&] {
        unregisterHandlers(dll);
        return false;
    };
    for (const Handler& handler : {thumbnail, preview}) {
        std::vector<std::wstring> bindings;
        for (const auto& ext : extensions) {
            if (available(handler, ext))
                bindings.push_back(L"Software\\Classes\\" + handler.binding(ext));
        }
        if (bindings.empty())
            continue;
        if (!write(handler.serverKey(), nullptr, dll)
                || !write(handler.serverKey(), L"ThreadingModel", L"Apartment")
                || !write(handler.classKey(), nullptr, handler.description))
            return rollback();
        if (handler.pane) {
            // Windows' standard, low-integrity Prevhost surrogate.
            if (!write(handler.classKey(), L"AppID", L"{6D2B5079-2F0B-48DD-AB7F-97CEC514D30B}")
                    || !write(previewList, handler.id, handler.description))
                return rollback();
        }
        for (const auto& key : bindings) {
            if (!write(key, nullptr, handler.id))
                return rollback();
        }
        if (handler.pane)
            *previewCount = int(bindings.size());
        else
            *thumbnailCount = int(bindings.size());
    }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST, nullptr, nullptr);
    return true;
}

} // namespace Vexo::Explorer
