/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include <QtCore/QtGlobal>
#ifdef Q_OS_WIN
#  include <windows.h>
#endif

#include "../base/occ_handle.h"
#include "qtopengl_utils.h"
#include "widget_occ_view.h"

#ifdef VEXO_USE_EGL
#  include <QtGui/QOpenGLContext>
#  include <QtGui/QWindow>
#else
#  include "occt_window.h"
#  include <Aspect_DisplayConnection.hxx>
#  include <QtGui/QResizeEvent>
#endif
#include <OpenGl_GraphicDriver.hxx>
#include <Standard_Failure.hxx>
#include <gsl/util>

namespace Vexo {

IWidgetOccView::Creator& IWidgetOccView::creator()
{
    static Creator fn = &createFallback;
    return fn;
}

void IWidgetOccView::setCreator(IWidgetOccView::Creator fn)
{
    creator() = std::move(fn);
}

IWidgetOccView* IWidgetOccView::create(const OccHandle<V3d_View>& view, QWidget* parent)
{
    return creator()(view, parent);
}

QOpenGLWidgetOccView::QOpenGLWidgetOccView(const OccHandle<V3d_View>& view, QWidget* parent)
    : QOpenGLWidget(parent),
      IWidgetOccView(view)
{
    this->setAttribute(Qt::WA_AcceptTouchEvents);
    this->setMouseTracking(true);
    this->setBackgroundRole(QPalette::NoRole);

    this->setUpdatesEnabled(true);
    this->setUpdateBehavior(QOpenGLWidget::NoPartialUpdate);
}

QOpenGLWidgetOccView::~QOpenGLWidgetOccView()
{
}

void QOpenGLWidgetOccView::redraw()
{
    this->update();
}

QOpenGLWidgetOccView* QOpenGLWidgetOccView::create(const OccHandle<V3d_View>& view, QWidget* parent)
{
    return new QOpenGLWidgetOccView(view, parent);
}

OccHandle<Graphic3d_GraphicDriver> QOpenGLWidgetOccView::createCompatibleGraphicsDriver()
{
#ifdef VEXO_USE_EGL
    auto driver = makeOccHandle<OpenGl_GraphicDriver>(nullptr, false);
#else
    auto driver = makeOccHandle<OpenGl_GraphicDriver>(new Aspect_DisplayConnection, false);
#endif
    // Qt owns the framebuffer and swaps the buffers.
    driver->ChangeOptions().buffersNoSwap = true;
    driver->ChangeOptions().buffersOpaqueAlpha = true;
    driver->ChangeOptions().useSystemBuffer = false;
    return driver;
}

void QOpenGLWidgetOccView::initializeGL()
try
{
    // SetWindow can leave an old or partially initialized window on failure.
    m_glReady = false;
    const auto restoreFramebuffer = gsl::finally([this] { this->makeCurrent(); });
    auto driver = OccHandle<OpenGl_GraphicDriver>::DownCast(this->v3dView()->Viewer()->Driver());
    QtOpenGlUtils::setCapsFromSurfaceFormat(driver->ChangeOptions(), this->format());

#ifdef VEXO_USE_EGL
    // QOpenGLWidget can be surfaceless. Give OCCT a Qt-owned EGL surface
    // during initialization so it never requests a Wayland pbuffer.
    auto surface = window()->windowHandle();
    if (!surface || !context()->makeCurrent(surface)) {
        Message::SendFail() << "Cannot activate the Qt window surface";
        return;
    }
    // OCCT queries GL_BACK_LEFT on the window. Qt's glBindFramebuffer wrapper
    // redirects zero to the widget FBO, so use the native entry point here.
    using BindFramebuffer = void (*)(GLenum, GLuint);
    auto bind = reinterpret_cast<BindFramebuffer>(context()->getProcAddress("glBindFramebuffer"));
    if (bind)
        bind(GL_FRAMEBUFFER, 0);
#endif
    auto nativeWin = (Aspect_Drawable)this->effectiveWinId();
    const QSize framebuffer = size() * devicePixelRatioF();
    const Graphic3d_Vec2i viewSize(framebuffer.width(), framebuffer.height());

    if (!QtOpenGlUtils::initializeGlWindow(this->v3dView(), nativeWin, viewSize, this->devicePixelRatioF())) {
        Message::SendFail() << "OpenGl_Context is unable to wrap OpenGL context";
        return;
    }

    // NOTE
    // OpenCascade's MSAA path uses multisample textures and GLSL "sampler2DMS" which require either
    // OpenGL 3.2(GLSL 1.50) or the extension GL_ARB_texture_multisample. Without these, the Fragment
    // Shader[occt_blit_msaa4_gamma] fails to compile causing FBO blit errors.
    // Therefore MSAA is enabled only when GL >= 3.2 is available
    const auto& shared = driver->GetSharedContext();
    if (!shared)
        return;
    if (shared->IsGlGreaterEqual(3, 2))
        enableMsaa4x();

    m_glReady = true;
}
catch (const Standard_Failure& error)
{
    Message::SendFail() << "Cannot initialize OCCT viewport: " << error.GetMessageString();
}

void QOpenGLWidgetOccView::paintGL()
{
    auto nativeWin = (Aspect_Drawable)this->effectiveWinId();
    const auto& window = this->v3dView()->Window();
    if (!m_glReady || !window || window->NativeHandle() != QtOpenGlUtils::glNativeWindow(nativeWin)) {
        // Qt can recreate the native window on reparenting or screen disconnection.
        this->initializeGL();
        if (!m_glReady)
            return;
    }

    // Wrap FBO created by QOpenGLFramebufferObject
    if (!QtOpenGlUtils::initializeGlFramebufferObject(this->v3dView(), devicePixelRatioF())) {
        Message::SendWarning() << "Default FBO wrapper creation failed";
        return;
    }

    // Reset global GL state from Qt before redrawing OCCT
    QtOpenGlUtils::resetGlStateBeforeOcct(this->v3dView());

    runPaintCallback();

    // Flush pending input events and redraw the viewer
    //Handle(V3d_View) aView = !myFocusView.IsNull() ? myFocusView : myView;
    //aView->InvalidateImmediate();
    //AIS_ViewController::FlushViewEvents(myContext, aView, true);
    this->v3dView()->Redraw();

    // Reset global GL state after OCCT before redrawing Qt
    QtOpenGlUtils::resetGlStateAfterOcct(this->v3dView());
}

#ifndef VEXO_USE_EGL
QWidgetOccView::QWidgetOccView(const OccHandle<V3d_View>& view, QWidget* parent)
    : QWidget(parent),
      IWidgetOccView(view)
{
    this->setMouseTracking(true);
    this->setBackgroundRole(QPalette::NoRole);

    // Avoid Qt background clears to improve resizing speed
    this->setAutoFillBackground(false);
    this->setAttribute(Qt::WA_NoSystemBackground);
    this->setAttribute(Qt::WA_PaintOnScreen);
}

void QWidgetOccView::redraw()
{
    this->v3dView()->Redraw();
}

IWidgetOccView* IWidgetOccView::createFallback(const OccHandle<V3d_View>& view, QWidget* parent)
{
    return new QWidgetOccView(view, parent);
}

void QWidgetOccView::showEvent(QShowEvent*)
{
    if (this->v3dView()->Window().IsNull()) {
        auto hWnd = makeOccHandle<OcctWindow>(this);
        this->v3dView()->SetWindow(hWnd);
        if (!hWnd->IsMapped())
            hWnd->Map();

        this->v3dView()->MustBeResized();
        enableMsaa4x();
    }
}

void QWidgetOccView::paintEvent(QPaintEvent*)
{
    runPaintCallback();
    this->v3dView()->Redraw();
}

void QWidgetOccView::resizeEvent(QResizeEvent* event)
{
    if (!event->spontaneous())
        this->v3dView()->MustBeResized();
}
#endif

} // namespace Vexo
