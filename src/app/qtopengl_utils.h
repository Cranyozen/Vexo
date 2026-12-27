/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/occ_handle.h"

#include <QtGui/QSurfaceFormat>

#include <Aspect_Drawable.hxx>
#include <Graphic3d_Vec2.hxx>
#include <Standard_Version.hxx>
#include <V3d_View.hxx>
class OpenGl_Caps;
class OpenGl_Context;

namespace Vexo::QtOpenGlUtils {

// Perform global Qt platform setup - to be called before QCoreApplication creation
// On Linux let Qt select the platform plugin before choosing an OCCT viewport.
void platformSetup(int argc, char* argv[]);

// Define default Qt surface format for GL context
QSurfaceFormat surfaceFormat(QSurfaceFormat::OpenGLContextProfile profile, bool debug = false);

// OpenCascade GL caps from Qt surface format
void setCapsFromSurfaceFormat(OpenGl_Caps& caps, const QSurfaceFormat& format);

// Return active native window bound to OpenGL context
Aspect_Drawable glNativeWindow(Aspect_Drawable nativeWin);

OccHandle<OpenGl_Context> glContext(const OccHandle<V3d_View>& view);

// Cleanup up global GL state after Qt before redrawing OpenCascade view
void resetGlStateBeforeOcct(const OccHandle<V3d_View>& view);

// Cleanup up global GL state after OCCT before redrawing Qt
void resetGlStateAfterOcct(const OccHandle<V3d_View>& view);

// Initialize native window for OpenCascade view
bool initializeGlWindow(
    const OccHandle<V3d_View>& view, Aspect_Drawable nativeWin, const Graphic3d_Vec2i& size, double pixelRatio
);

// Wrap FBO created by QOpenGLFramebufferObject to OpenCascade viewe target
bool initializeGlFramebufferObject(const OccHandle<V3d_View>& view, double pixelRatio);

} // namespace Vexo::QtOpenGlUtils
