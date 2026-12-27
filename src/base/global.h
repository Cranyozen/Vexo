/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#if defined(WIN64) || defined(_WIN64) || defined(__WIN64__) || defined(WIN32) || defined(_WIN32) || defined(__WIN32__) || defined(__NT__)
#  define VEXO_OS_WINDOWS
#elif defined(__APPLE__)
#  define VEXO_OS_MAC
#elif defined(__linux__) || defined(__linux)
#  define VEXO_OS_LINUX
#elif defined(__ANDROID__) || defined(ANDROID)
#  define VEXO_OS_ANDROID
#  define VEXO_OS_LINUX
#elif defined(__WEBOS__)
#  define VEXO_OS_WEBOS
#  define VEXO_OS_LINUX
#elif defined(__EMSCRIPTEN__)
#  define VEXO_OS_WASM
#endif

#if !defined(VEXO_OS_WINDOWS)
#  define VEXO_OS_UNIX
#endif

namespace Vexo {

enum class CheckState { Off, Partially, On };

} // namespace Vexo
