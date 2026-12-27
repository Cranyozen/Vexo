/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

// Auxiliary file to avoid OpenGL macros collisions between Qt and OpenCascade headers.

#include <functional>
#include <map>
#include <string>
#include <variant>

namespace Vexo::Internal {

using InfoValue = std::variant<bool, int, double, std::string>;
using OccOpenGlInfos = std::map<std::string, InfoValue, std::less<>>;
OccOpenGlInfos getOccOpenGlInfos();

} // namespace Vexo::Internal
