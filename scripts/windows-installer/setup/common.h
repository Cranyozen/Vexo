#pragma once

#ifndef _WIN32_WINNT
#define _WIN32_WINNT 0x0A00
#endif
#ifndef WINVER
#define WINVER 0x0A00
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <winreg.h>
#include <commctrl.h>
#include <objbase.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shlwapi.h>
#include <shobjidl.h>
#include <knownfolders.h>

#include <array>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#ifndef HKCU
#define HKCU HKEY_CURRENT_USER
#endif

#if defined(__has_include)
#if __has_include("version_generated.h")
#include "version_generated.h"
#endif
#endif
#ifndef VEXO_VERSION_STRING
#define VEXO_VERSION_STRING L"0.0.0"
#endif

namespace vexo {

inline constexpr wchar_t kAppName[] = L"Vexo";
inline constexpr wchar_t kVersion[] = VEXO_VERSION_STRING;
inline constexpr wchar_t kUninstallKey[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\Vexo";
inline constexpr wchar_t kCapabilitiesKey[] = L"Software\\Vexo\\Capabilities";
inline constexpr wchar_t kRegisteredApplicationsKey[] = L"Software\\RegisteredApplications";
inline constexpr wchar_t kLegacyProgId[] = L"Vexo.Model";
inline constexpr wchar_t kUninstallExe[] = L"uninstall.exe";
inline constexpr wchar_t kManifestName[] = L"install-manifest.txt";
inline constexpr int kResLicense = 100;
inline constexpr int kRes7zr = 101;

inline constexpr std::array<const wchar_t*, 23> kExtensions = {
    L".step", L".stp", L".iges", L".igs", L".brep", L".dxf", L".stl",
    L".obj", L".ply", L".off", L".amf", L".3mf", L".zpac", L".gltf",
    L".glb", L".wrl", L".vrml", L".fbx", L".3ds", L".dae", L".blend",
    L".x3d", L".x"
};

inline constexpr UINT kMsgInstallFailure = WM_APP + 3;

struct InstallOptions {
    std::function<int(const std::wstring&, bool)> onFailure;
    std::wstring installDir;
    bool desktopShortcut = true;
    bool startMenuShortcut = true;
    bool fileAssociations = true;
    bool launchApp = false;
    bool silent = false;
    std::wstring logPath;
};

struct UninstallOptions {
    std::wstring installDir;
    bool removeUserData = false;
    bool silent = false;
    bool fromTemp = false;
    std::wstring logPath;
};

using ProgressFn = std::function<void(int percent, const std::wstring& detail)>;

struct OpResult {
    bool ok = false;
    bool pendingReboot = false;
    std::wstring error;
    std::wstring warning;
};

struct WorkerResult {
    bool ok = false;
    bool pendingReboot = false;
    std::wstring error;
    std::wstring warning;
};

inline constexpr UINT kMsgProgress = WM_APP + 1;
inline constexpr UINT kMsgDone = WM_APP + 2;

} // namespace vexo
