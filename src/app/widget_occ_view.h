/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/occ_handle.h"

#include <Graphic3d_GraphicDriver.hxx>
#include <Standard_Version.hxx>
#include <V3d_View.hxx>

#include <QtWidgets/QWidget>
#include <QOpenGLWidget>

#include <functional>

namespace Vexo {

// Base interface for bridging Qt and OpenCascade 3D view
// IWidgetOccView does not handle input devices interaction like keyboard and mouse
class IWidgetOccView {
public:
    virtual ~IWidgetOccView() = default;

    const OccHandle<V3d_View>& v3dView() const { return m_view; }

    void onNextPaint(std::function<void(V3d_View&)> callback)
    {
        m_onPaint = std::move(callback);
        widget()->update();
    }

    virtual void redraw() = 0;
    virtual QWidget* widget() = 0;
    virtual bool supportsWidgetOpacity() const = 0;

    using Creator = std::function<IWidgetOccView* (const OccHandle<V3d_View>&, QWidget*)>;
    static void setCreator(Creator fn);
    static IWidgetOccView* create(const OccHandle<V3d_View>& view, QWidget* parent = nullptr);

protected:
    void enableMsaa4x()
    {
        if (m_view->Viewer()->Driver()->InquireLimit(Graphic3d_TypeOfLimit_MaxMsaa) >= 4)
            m_view->ChangeRenderingParams().NbMsaaSamples = 4;
    }

    void runPaintCallback()
    {
        if (!m_onPaint)
            return;
        std::function<void(V3d_View&)> callback;
        callback.swap(m_onPaint);
        callback(*m_view);
    }

    explicit IWidgetOccView(const OccHandle<V3d_View>& view) : m_view(view) {}

private:
    static IWidgetOccView* createFallback(const OccHandle<V3d_View>& view, QWidget* parent);
    static Creator& creator();

    std::function<void(V3d_View&)> m_onPaint;
    OccHandle<V3d_View> m_view;
};

// Provides OpenCascade view that reuses OpenGL context created by QOpenGLWidget
// Widgets on top will be blended by Qt naturally
// Integration of OpenCascade 7.6 with QOpenGLWidget allows widgets with translucid background to be
// correctly displayed over V3d_View
// QOpenGLWidgetOccView implementation is based on https://github.com/gkv311/occt-samples-qopenglwidget
class QOpenGLWidgetOccView : public QOpenGLWidget, public IWidgetOccView {
public:
    QOpenGLWidgetOccView(const OccHandle<V3d_View>& view, QWidget* parent = nullptr);
    ~QOpenGLWidgetOccView();

    void redraw() override;
    QWidget* widget() override { return this; }
    bool supportsWidgetOpacity() const override { return true; }

    static QOpenGLWidgetOccView* create(const OccHandle<V3d_View>& view, QWidget* parent);
    static OccHandle<Graphic3d_GraphicDriver> createCompatibleGraphicsDriver();

protected:
    // -- QOpenGLWidget
    void initializeGL() override;
    void paintGL() override;

private:
    bool m_glReady = false;
};

#ifndef VEXO_USE_EGL
// Fallback using traditional QWidget wrapper, no translucid background support
class QWidgetOccView : public QWidget, public IWidgetOccView {
public:
    QWidgetOccView(const OccHandle<V3d_View>& view, QWidget* parent = nullptr);

    void redraw() override;
    QWidget* widget() override { return this; }
    bool supportsWidgetOpacity() const override { return false; }

protected:
    // -- QWidget
    void showEvent(QShowEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    QPaintEngine* paintEngine() const override { return nullptr; }
};
#endif

} // namespace Vexo
