// SPDX-License-Identifier: BSD-2-Clause
#pragma once

// Shared with the native Explorer extension, which has no Qt or OCCT dependency.
namespace Vexo::PreviewFormat {
inline constexpr int width = 912;
inline constexpr int height = 576;
// Bump for changes to the camera, lighting, display mode or alpha format.
inline constexpr char version[] = "vexo-10-transparent";
}
