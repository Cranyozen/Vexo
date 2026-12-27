/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#ifdef _WIN32
#  include <windows.h>
#endif

#include "qtopengl_utils.h"

#include <QtCore/QCoreApplication>
#include <QtGui/QGuiApplication>

#include <Aspect_NeutralWindow.hxx>
#include <OpenGl_Caps.hxx>
#include <OpenGl_Context.hxx>
#include <OpenGl_FrameBuffer.hxx>
#include <OpenGl_GlCore20.hxx>
#include <OpenGl_GraphicDriver.hxx>
#include <OpenGl_View.hxx>
#include <OpenGl_Window.hxx>
#include <Standard_Version.hxx>

#ifdef VEXO_USE_EGL
#  include <EGL/egl.h>
#endif

#include <cstring>

namespace Vexo::QtOpenGlUtils {

namespace {

//! Class making DevicePixelRatio() configurable
class OcctNeutralWindow : public Aspect_NeutralWindow {
public:
    OcctNeutralWindow() = default;

    double DevicePixelRatio() const override { return m_pixelRatio; }
    void SetDevicePixelRatio(double ratio) { m_pixelRatio = ratio; }

private:
    double m_pixelRatio = 1.;
};

// OpenGL FBO subclass for wrapping FBO created by Qt using GL_RGBA8 texture format instead of GL_SRGB8_ALPHA8.
// This FBO is set to OpenGl_Context::SetDefaultFrameBuffer() as a final target.
// Subclass calls OpenGl_Context::SetFrameBufferSRGB() with sRGB=false flag,
// which asks OCCT to disable GL_FRAMEBUFFER_SRGB and apply sRGB gamma correction manually.
//
// Note this is using patch https://github.com/gkv311/occt-samples-qopenglwidget/commit/32c997ce281422ce7dcf4f7e1e529fbdf7dc642c
// See also https://github.com/gkv311/occt-samples-qopenglwidget/issues/3
class OcctQtFrameBuffer : public OpenGl_FrameBuffer {
    DEFINE_STANDARD_RTTI_INLINE(OcctQtFrameBuffer, OpenGl_FrameBuffer)
public:
    OcctQtFrameBuffer() = default;

    void BindBuffer(const OccHandle<OpenGl_Context>& ctx) override
    {
        OpenGl_FrameBuffer::BindBuffer(ctx);
        ctx->SetFrameBufferSRGB(true, false);
        // NOTE: commenting the line just above makes the FBO to work on some configs(eg VM Ubuntu 18.04)
    }

    void BindDrawBuffer(const OccHandle<OpenGl_Context>& ctx) override
    {
        OpenGl_FrameBuffer::BindDrawBuffer(ctx);
        ctx->SetFrameBufferSRGB(true, false);
    }

    void BindReadBuffer(const OccHandle<OpenGl_Context>& ctx) override
    {
        OpenGl_FrameBuffer::BindReadBuffer(ctx);
    }
};

} // namespace

void platformSetup([[maybe_unused]]int argc, [[maybe_unused]]char* argv[])
{
#if defined(Q_OS_WIN)
    // Never use ANGLE on Windows, since OCCT 3D Viewer does not expect this.
    // Note: use Qt::AA_UseOpenGLES for embedded systems
    QCoreApplication::setAttribute(Qt::AA_UseDesktopOpenGL);
#endif

#ifdef VEXO_USE_EGL
    // Select EGL if Qt runs on X11. This does not select the xcb platform.
    if (!qEnvironmentVariableIsSet("QT_XCB_GL_INTEGRATION"))
        qputenv("QT_XCB_GL_INTEGRATION", "xcb_egl");
#endif

#if defined(Q_OS_HAIKU)
    bool hasPlatform = qEnvironmentVariableIsSet("QT_QPA_PLATFORM");
    for (int i = 1; i < argc; ++i)
        hasPlatform |= std::strcmp(argv[i], "-platform") == 0;
    if (!hasPlatform)
        qputenv("QT_QPA_PLATFORM", "haiku");
#endif

    // Request Qt to share resources between OpenGL contexts like QOpenGLWidget and QQuickWidget
    // Allows detaching OCCT 3D Viewer widget inside QDockWidget into new top-level window
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

/*
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // Workaround for some bugs in Qt5
    if (!qEnvironmentVariableIsSet("QT_ENABLE_GLYPH_CACHE_WORKAROUND"))
        qputenv("QT_ENABLE_GLYPH_CACHE_WORKAROUND", "1");
#endif
*/

    // Global OpenGL setup managed by Qt
    QSurfaceFormat::setDefaultFormat(
        QtOpenGlUtils::surfaceFormat(QSurfaceFormat::NoProfile, false/*!debug*/)
    );

    // Ask Qt managing rendering from GUI thread instead of QSGRenderThread for QtQuick applications
    /*
    if (!qEnvironmentVariableIsSet("QSG_RENDER_LOOP"))
        qputenv("QSG_RENDER_LOOP", "basic");
    */

#if QT_VERSION_MAJOR == 5
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
#if QT_VERSION_MINOR >= 14
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
#endif
#endif
}

QSurfaceFormat surfaceFormat(QSurfaceFormat::OpenGLContextProfile profile, bool debug)
{
    const bool isDeepColor = false;
    if (profile == QSurfaceFormat::NoProfile) {
        profile = QSurfaceFormat::CompatibilityProfile;
#ifdef __APPLE__
        // Suppress Qt warning "QCocoaGLContext: Falling back to unshared context"
        profile = QSurfaceFormat::CoreProfile;
#endif
    }

    QSurfaceFormat glFormat;
    if (isDeepColor) {
        glFormat.setRedBufferSize(10);
        glFormat.setGreenBufferSize(10);
        glFormat.setBlueBufferSize(10);
        glFormat.setAlphaBufferSize(2);
    }

    glFormat.setDepthBufferSize(24);
    glFormat.setStencilBufferSize(8);
    glFormat.setProfile(profile);
    if (profile == QSurfaceFormat::CoreProfile)
        glFormat.setVersion(4, 5);

    // Request sRGBColorSpace color-space to meet OCCT expectations or use OcctQtFrameBuffer fallback
    /*
#if (QT_VERSION_MAJOR > 5) || (QT_VERSION_MAJOR == 5 && QT_VERSION_MINOR >= 10)
    glFormat.setColorSpace(QSurfaceFormat::sRGBColorSpace);
#endif
    */

    if (debug)
        glFormat.setOption(QSurfaceFormat::DebugContext, true);

    return glFormat;
}

void setCapsFromSurfaceFormat(OpenGl_Caps& caps, const QSurfaceFormat& format)
{
    caps.contextDebug = format.testOption(QSurfaceFormat::DebugContext);
    caps.contextSyncDebug = caps.contextDebug;
    caps.contextCompatible = format.profile() != QSurfaceFormat::CoreProfile;
    caps.buffersDeepColor =
        format.redBufferSize() == 10
        && format.greenBufferSize() == 10
        && format.blueBufferSize() == 10
    ;
}

Aspect_Drawable glNativeWindow(Aspect_Drawable nativeWin)
{
#ifdef Q_OS_WIN
    HDC wglDevCtx = wglGetCurrentDC();
    HWND wglWin = WindowFromDC(wglDevCtx);
    nativeWin = (Aspect_Drawable)wglWin;
#endif

    return nativeWin;
}

OccHandle<OpenGl_Context> glContext(const OccHandle<V3d_View>& view)
{
    auto glView = OccHandle<OpenGl_View>::DownCast(view->View());
    return glView->GlWindow()->GetGlContext();
}

void resetGlStateBeforeOcct(const OccHandle<V3d_View>& view)
{
    OccHandle<OpenGl_Context> glCtx = QtOpenGlUtils::glContext(view);
    if (glCtx.IsNull())
        return;

    if (glCtx->core20fwd != nullptr) {
        // Shouldn't be a problem in most cases, but make sure to unbind active GLSL program
        glCtx->core20fwd->glUseProgram(0);
    }

    // Qt leaves GL_BLEND enabled after drawing semitransparent elements, but OCCT doesn't reset its
    // state before drawing opaque objects. Disable also texture bindings left by Qt.
    glCtx->core11fwd->glBindTexture(GL_TEXTURE_2D, 0);
    glCtx->core11fwd->glDisable(GL_BLEND);
    if (glCtx->core11ffp != nullptr) {
        glCtx->core11fwd->glDisable(GL_ALPHA_TEST);
        glCtx->core11fwd->glDisable(GL_TEXTURE_2D);
    }
}

void resetGlStateAfterOcct(const OccHandle<V3d_View>& view)
{
    OccHandle<OpenGl_Context> glCtx = QtOpenGlUtils::glContext(view);
    if (glCtx.IsNull())
        return;

    // Qt expects default OpenGL pack/unpack alignment setup, while OCCT manages it dynamically
    // Without resetting alignment setup, Qt will draw some textures corrupted(like fonts)
    glCtx->core11fwd->glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glCtx->core11fwd->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

    if (glCtx->core15fwd != nullptr) {
        // Qt expects first texture object to be bound,
        // but OCCT might leave another object bound within multi-texture mapping
        glCtx->core15fwd->glActiveTexture(GL_TEXTURE0);
    }
}

bool initializeGlWindow(
        const OccHandle<V3d_View>& view, Aspect_Drawable nativeWin, const Graphic3d_Vec2i& size, double pixelRatio
    )
{
    auto driver = OccHandle<OpenGl_GraphicDriver>::DownCast(view->Viewer()->Driver());
#ifdef VEXO_USE_EGL
    const auto display = eglGetCurrentDisplay();
    const auto context = eglGetCurrentContext();
    if (display == EGL_NO_DISPLAY || context == EGL_NO_CONTEXT || eglGetCurrentSurface(EGL_DRAW) == EGL_NO_SURFACE)
        return false;
    if ((driver->getRawGlDisplay() != display || driver->getRawGlContext() != context || !driver->getRawGlConfig())
            && !driver->InitEglContext(display, context, nullptr))
        return false;
    // Wait for the widget framebuffer in paintGL() before drawing.
    view->SetImmediateUpdate(false);
#else
    auto glCtx = makeOccHandle<OpenGl_Context>();
    if (!glCtx->Init(!driver->Options().contextCompatible)) {
        Message::SendFail() << "Error: OpenGl_Context is unable to wrap OpenGL context";
        return false;
    }

    const auto context = glCtx->RenderingContext();
#endif
    auto window = OccHandle<OcctNeutralWindow>::DownCast(view->Window());
    if (window.IsNull()) {
        window = makeOccHandle<OcctNeutralWindow>();
        window->SetVirtual(true);
    }

    window->SetNativeHandle(QtOpenGlUtils::glNativeWindow(nativeWin));
    window->SetSize(size.x(), size.y());
    window->SetDevicePixelRatio(pixelRatio);
    view->SetWindow(window, context);
    view->MustBeResized();
    view->Invalidate();
    for (const OccHandle<V3d_View>& subview : view->Subviews()) {
        subview->MustBeResized();
        subview->Invalidate();
    }

    return true;
}

bool initializeGlFramebufferObject(const OccHandle<V3d_View>& view, double pixelRatio)
{
    OccHandle<OpenGl_Context> glCtx = QtOpenGlUtils::glContext(view);
    OccHandle<OpenGl_FrameBuffer> defaultFbo = glCtx->DefaultFrameBuffer();
    if (defaultFbo.IsNull()) {
        defaultFbo = makeOccHandle<OcctQtFrameBuffer>();
        glCtx->SetDefaultFrameBuffer(defaultFbo);
    }

    if (!defaultFbo->InitWrapper(glCtx)) {
        defaultFbo.Nullify();
        Message::DefaultMessenger()->Send("Default FBO wrapper creation failed", Message_Fail);
        return false;
    }

    Graphic3d_Vec2i viewSizeOld;
    const Graphic3d_Vec2i viewSizeNew = defaultFbo->GetVPSize();
    auto window = OccHandle<OcctNeutralWindow>::DownCast(view->Window());
    window->Size(viewSizeOld.x(), viewSizeOld.y());
    if (viewSizeNew != viewSizeOld || window->DevicePixelRatio() != pixelRatio) {
        window->SetDevicePixelRatio(pixelRatio);
        window->SetSize(viewSizeNew.x(), viewSizeNew.y());
        view->MustBeResized();
        view->Invalidate();
        for (const OccHandle<V3d_View>& subview : view->Subviews()) {
            subview->MustBeResized();
            subview->Invalidate();
            defaultFbo->SetupViewport(glCtx);
        }
    }

    return true;
}

} // namespace Vexo::QtOpenGlUtils
