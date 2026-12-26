#pragma once

#include "common.h"

namespace vexo {

OpResult InstallVexo(const InstallOptions& options, const ProgressFn& progress = {});
OpResult UninstallVexo(const UninstallOptions& options, const ProgressFn& progress = {});

// Used by the interactive window before starting the worker thread.
bool ValidateInstallDestination(const std::wstring& dir, std::wstring& error);

} // namespace vexo
