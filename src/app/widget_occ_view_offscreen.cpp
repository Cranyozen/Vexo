// SPDX-License-Identifier: BSD-2-Clause

#ifdef VEXO_USE_EGL

#include "widget_occ_view.h"

#include <Aspect_NeutralWindow.hxx>
#include <Image_PixMap.hxx>
#include <QtGui/QPainter>

namespace Vexo {
namespace {

class OffscreenWindow : public Aspect_NeutralWindow {
public:
    double DevicePixelRatio() const override { return pixelRatio; }
    double pixelRatio = 1.;
};

class OffscreenOccView : public QWidget, public IWidgetOccView {
public:
    OffscreenOccView(const OccHandle<V3d_View>& view, QWidget* parent)
        : QWidget(parent), IWidgetOccView(view), m_window(new OffscreenWindow)
    {
        m_window->SetVirtual(true);
        setMouseTracking(true);
        setAttribute(Qt::WA_AcceptTouchEvents);
        setAttribute(Qt::WA_OpaquePaintEvent);
    }

    QWidget* widget() override { return this; }
    bool supportsWidgetOpacity() const override { return true; }
    void redraw() override { update(); }

protected:
    void showEvent(QShowEvent*) override
    {
        // The wireframe preview can request FitAll before the first paint.
        prepareFrame();
    }

    void paintEvent(QPaintEvent*) override
    {
        prepareFrame();
        runPaintCallback();

        QPainter painter(this);
        Image_PixMap image;
        if (!readFrame(image)) {
            painter.fillRect(rect(), palette().window());
            painter.drawText(rect(), Qt::AlignCenter, tr("Offscreen rendering failed"));
            return;
        }

        // Read OpenGL rows in one pass and flip them during composition.
        if (!image.IsTopDown()) {
            painter.translate(0, height());
            painter.scale(1, -1);
        }
        painter.drawImage(rect(), m_frame);
    }

private:
    void prepareFrame()
    {
        const double ratio = devicePixelRatioF();
        const QSize pixels = size() * ratio;
        if (pixels.isEmpty() || (m_frame.size() == pixels && m_window->pixelRatio == ratio))
            return;

        const auto& view = v3dView();
        m_window->pixelRatio = ratio;
        m_window->SetSize(pixels.width(), pixels.height());
        if (view->Window().IsNull()) {
            view->SetWindow(m_window);
            enableMsaa4x();
        }

        const auto& renderer = view->View();
        auto previous = renderer->FBO();
        if (previous) {
            renderer->SetFBO({});
            renderer->FBORelease(previous);
        }
        renderer->SetFBO(renderer->FBOCreate(pixels.width(), pixels.height()));
        view->MustBeResized();
        m_frame = QImage(pixels, QImage::Format_RGBX8888);
    }

    bool readFrame(Image_PixMap& image)
    {
        const auto& renderer = v3dView()->View();
        if (m_frame.isNull() || !renderer->FBO())
            return false;

        if (!image.InitWrapper(Image_Format_RGBA, m_frame.bits(), m_frame.width(),
                               m_frame.height(), m_frame.bytesPerLine()))
            return false;

        v3dView()->Redraw();
        return renderer->BufferDump(image, Graphic3d_BT_RGBA);
    }

    OccHandle<OffscreenWindow> m_window;
    QImage m_frame;
};

} // namespace

IWidgetOccView* IWidgetOccView::createFallback(const OccHandle<V3d_View>& view, QWidget* parent)
{
    return new OffscreenOccView(view, parent);
}

} // namespace Vexo

#endif
