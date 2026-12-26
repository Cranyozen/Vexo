#pragma once

#include "common.h"

namespace vexo {

struct InstallerStartInfo {
    std::wstring installDir;
    std::wstring previousVersion;
    bool upgrade = false;
    bool initialDesktop = true;
    bool initialStartMenu = true;
    bool initialAssociations = true;
    bool initialRun = true;
    std::wstring logPath;
};

int RunInstallerWindow(HINSTANCE instance, const InstallerStartInfo& start);
int RunUninstallerWindow(HINSTANCE instance, const UninstallOptions& options, bool* succeeded = nullptr);

} // namespace vexo
