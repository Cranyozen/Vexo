/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "button_flat.h"
#include "theme.h"

#include <QtCore/QSignalBlocker>
#include <QtGui/QCursor>
#include <QtGui/QMouseEvent>
#include <QtGui/QPainter>
#include <QAction> // WARNING Qt5 <QtWidgets/...> / Qt6 <QtGui/...>
#include <QtCore/QtDebug>

namespace Vexo {

ButtonFlat::ButtonFlat(QWidget* parent)
    : QWidget(parent),
      m_iconSize(16, 16),
      m_hoverBrush(vexoTheme()->color(Theme::Color::ButtonFlat_Hover)),
      m_checkedBrush(vexoTheme()->color(Theme::Color::ButtonFlat_Checked))
{
    this->setBackgroundBrush(vexoTheme()->color(Theme::Color::ButtonFlat_Background));
    this->setFixedSize(24, 24);
}

bool ButtonFlat::isCheckable() const
{
    return m_isCheckable;
}

void ButtonFlat::setCheckable(bool on)
{
    m_isCheckable = on;
}

bool ButtonFlat::isChecked() const
{
    return m_isCheckable ? m_isChecked : false;
}

void ButtonFlat::setChecked(bool on)
{
    if (!m_isCheckable)
        return;

    if (m_defaultAction != nullptr)
        m_defaultAction->setChecked(on);
    else
        m_isChecked = on;

    emit this->checked(on);
    this->update();
}

const QIcon& ButtonFlat::icon() const
{
    return m_icon;
}

void ButtonFlat::setIcon(const QIcon& icon)
{
    m_icon = icon;
}

const QSize& ButtonFlat::iconSize() const
{
    return m_iconSize;
}

void ButtonFlat::setIconSize(const QSize& size)
{
    m_iconSize = size;
}

QAction* ButtonFlat::defaultAction() const
{
    return m_defaultAction;
}

void ButtonFlat::setDefaultAction(QAction* action)
{
    m_defaultAction = action;
    this->syncToAction();
    QObject::connect(action, &QAction::triggered, this, &ButtonFlat::clicked);
    QObject::connect(action, &QAction::changed, this, &ButtonFlat::syncToAction);
}

const QBrush &ButtonFlat::hoverBrush() const
{
    return m_hoverBrush;
}

void ButtonFlat::setHoverBrush(const QBrush& brush)
{
    m_hoverBrush = brush;
    this->update();
}

const QBrush& ButtonFlat::checkedBrush() const
{
    return m_checkedBrush;
}

void ButtonFlat::setCheckedBrush(const QBrush& brush)
{
    m_checkedBrush = brush;
    this->update();
}

const QBrush& ButtonFlat::backgroundBrush() const
{
    return m_backgroundBrush;
}

void ButtonFlat::setBackgroundBrush(const QBrush& brush)
{
    m_backgroundBrush = brush;
    update();
}

void ButtonFlat::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    const QRect frame = this->frameGeometry();
    const QRect surface(0, 0, frame.width(), frame.height());
    const bool isEnabled = this->isEnabled();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(Qt::NoPen);
    painter.setBrush(isEnabled && isChecked() ? m_checkedBrush :
                     isEnabled && m_isMouseHover ? m_hoverBrush : m_backgroundBrush);
    painter.drawRoundedRect(surface.adjusted(1,1,-1,-1), 6, 6);

    const QRect iconRect(
        (surface.width() - m_iconSize.width()) / 2,
        (surface.height() - m_iconSize.height()) / 2,
        m_iconSize.width(),
        m_iconSize.height()
    );
    const QIcon::Mode iconMode = isEnabled ? QIcon::Normal : QIcon::Disabled;
    m_icon.paint(&painter, iconRect, Qt::AlignCenter, iconMode);
}

void ButtonFlat::enterEvent(QWidgetEnterEvent* event)
{
    m_isMouseHover = true;
    this->update();
    QWidget::enterEvent(event);
}

void ButtonFlat::leaveEvent(QEvent* event)
{
    m_isMouseHover = false;
    this->update();
    QWidget::leaveEvent(event);
}

void ButtonFlat::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        if (m_defaultAction != nullptr) {
            [[maybe_unused]] QSignalBlocker sigBlock(this);
            m_defaultAction->trigger();
        }

        if (m_isCheckable)
            this->setChecked(!m_isChecked);
        emit clicked();
    }

    QWidget::mouseReleaseEvent(event);
}

void ButtonFlat::syncToAction()
{
    this->setIcon(m_defaultAction->icon());
    this->setToolTip(m_defaultAction->toolTip());
    this->setEnabled(m_defaultAction->isEnabled());
    this->setVisible(m_defaultAction->isVisible());
    this->setChecked(m_defaultAction->isChecked());
    this->setCheckable(m_defaultAction->isCheckable());
}

} // namespace Vexo
