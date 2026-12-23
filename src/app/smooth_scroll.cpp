#include "smooth_scroll.h"

#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QHash>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTimer>
#include <QToolTip>
#include <QWheelEvent>
#include <cmath>

namespace Vexo {
namespace {

// Keep a continuous target across wheel ticks. Touchpads supply their own inertia.
class ScrollMotion final : public QObject {
public:
    explicit ScrollMotion(QScrollBar* bar) : QObject(bar), m_bar(bar)
    {
        m_frame.setTimerType(Qt::PreciseTimer);
        m_frame.setInterval(8);
        connect(bar, &QScrollBar::actionTriggered, &m_frame, &QTimer::stop);
        connect(bar, &QScrollBar::sliderPressed, &m_frame, &QTimer::stop);
        connect(bar, &QScrollBar::rangeChanged, &m_frame, &QTimer::stop);
        connect(bar, &QScrollBar::valueChanged, this, [this](int value) {
            // Keyboard navigation and scrollTo() take priority over pending motion.
            if (value != qRound(m_position))
                m_frame.stop();
        });
        connect(&m_frame, &QTimer::timeout, this, [this] {
            const double elapsed = m_clock.restart();
            m_position += (m_target - m_position) * (1. - std::exp(-elapsed / 42.));
            if (std::abs(m_target - m_position) < 0.5) {
                stop();
                m_position = m_target;
            }
            m_bar->setValue(qRound(m_position));
        });
    }

    void stop() { m_frame.stop(); }

    bool moveBy(int pixels, int angle, int lineHeight)
    {
        if (m_bar->minimum() == m_bar->maximum() || m_bar->isSliderDown())
            return false;
        if (m_bar->orientation() == Qt::Horizontal && m_bar->isRightToLeft()) {
            pixels = -pixels;
            angle = -angle;
        }
        if (pixels) {
            stop();
            const int before = m_bar->value();
            m_bar->setValue(before - pixels);
            return before != m_bar->value();
        }
        if (!angle)
            return false;
        const double step = qMin(double(m_bar->pageStep()),
                                 1.5 * lineHeight * QApplication::wheelScrollLines());
        const double delta = -angle * step / 120.;
        if (!m_frame.isActive())
            m_position = m_target = m_bar->value();
        if ((m_target - m_position) * delta < 0.)
            m_target = m_position;
        m_target = qBound(double(m_bar->minimum()), m_target + delta, double(m_bar->maximum()));
        if (m_target == m_position)
            return false;
        if (!m_frame.isActive()) {
            m_clock.start();
            m_frame.start();
        }
        return true;
    }

private:
    QScrollBar* m_bar;
    QTimer m_frame;
    QElapsedTimer m_clock;
    double m_position = 0.;
    double m_target = 0.;
};

class ScrollFilter final : public QObject {
public:
    using QObject::QObject;

private:
    bool eventFilter(QObject* object, QEvent* event) override
    {
        if (event->type() == QEvent::Show) {
            if (auto view = qobject_cast<QAbstractItemView*>(object)) {
                if (!qobject_cast<QHeaderView*>(view)) {
                    view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
                    view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
                }
            }
            return false;
        }

        if (event->type() != QEvent::Wheel && event->type() != QEvent::Hide)
            return false;
        auto widget = qobject_cast<QWidget*>(object);
        if (!widget)
            return false;
        auto area = qobject_cast<QAbstractScrollArea*>(widget->parentWidget());
        if (area && area->viewport() != widget)
            area = nullptr;
        auto bar = qobject_cast<QScrollBar*>(widget);
        if (bar && event->type() == QEvent::Wheel && bar->parentWidget())
            area = qobject_cast<QAbstractScrollArea*>(bar->parentWidget()->parentWidget());

        // Wheel over an inactive embedded editor should scroll the form.
        const bool editor = !area && event->type() == QEvent::Wheel && !widget->hasFocus()
                && (qobject_cast<QAbstractSpinBox*>(widget) || qobject_cast<QComboBox*>(widget));
        if (editor) {
            for (auto p = widget->parentWidget(); p && !area; p = p->parentWidget())
                area = qobject_cast<QAbstractScrollArea*>(p);
        }
        // QPlainTextEdit scrolls in text blocks, not pixels.
        if (!area || qobject_cast<QHeaderView*>(area) || qobject_cast<QPlainTextEdit*>(area))
            return false;

        auto vertical = area->verticalScrollBar();
        auto horizontal = area->horizontalScrollBar();
        if (event->type() == QEvent::Hide) {
            stop(vertical);
            stop(horizontal);
            return false;
        }
        auto wheel = static_cast<QWheelEvent*>(event);
        if (wheel->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier)) {
            stop(vertical);
            stop(horizontal);
            return false;
        }
        auto pixels = wheel->pixelDelta();
        auto angle = wheel->angleDelta();
        const bool sideways = bar ? bar->orientation() == Qt::Horizontal
                                  : bool(wheel->modifiers() & Qt::ShiftModifier);
        if (sideways && !pixels.x() && !angle.x()) {
            pixels = QPoint(pixels.y(), 0);
            angle = QPoint(angle.y(), 0);
        }
        if (!pixels.isNull())
            angle = {};
        const int line = area->fontMetrics().lineSpacing();
        bool handled = false;
        if (pixels.y() || angle.y())
            handled = motion(vertical)->moveBy(pixels.y(), angle.y(), line);
        if (pixels.x() || angle.x())
            handled |= motion(horizontal)->moveBy(pixels.x(), angle.x(), line);
        if (handled || editor) {
            QToolTip::hideText();
            wheel->accept();
            return true;
        }
        return false;
    }

    ScrollMotion* motion(QScrollBar* bar)
    {
        auto& item = m_motions[bar];
        if (!item) {
            item = new ScrollMotion(bar);
            connect(bar, &QObject::destroyed, this, [this, bar]{ m_motions.remove(bar); });
        }
        return item;
    }

    void stop(QScrollBar* bar)
    {
        if (auto item = m_motions.value(bar))
            item->stop();
    }

    QHash<QScrollBar*, ScrollMotion*> m_motions;
};
}

void installSmoothScrolling(QApplication* app)
{
    app->installEventFilter(new ScrollFilter(app));
}
}
