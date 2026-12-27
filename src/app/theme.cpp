/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "theme.h"
#include <QFile>
#include <QAction>
#include <QIconEngine>
#include <QPointer>
#include <QAbstractButton>
#include <QAbstractItemView>

#include "../base/meta_enum.h"

#include <QtGui/QImage>
#include <QtGui/QPalette>
#include <QtGui/QPainter>
#include <QtWidgets/QApplication>
#include <QtWidgets/QComboBox>
#include <QtWidgets/QProxyStyle>
#include <QtWidgets/QSplitter>
#include <QtWidgets/QSplitterHandle>
#include <QtWidgets/QStyleFactory>
#include <QtWidgets/QStyledItemDelegate>

#include <QtCore/QtDebug>

#include <unordered_map>

namespace Vexo {

namespace {

const QIcon& nullQIcon()
{
    static const QIcon null;
    return null;
}

// Provides a specific style dedicated to Vexo look and feel
// * One of the special things are the "header" combo boxes. This is the kind of QComboBox object
//   used in toolbar just below Vexo's main menubar.
//   These QComboBoxes look as "auto raised" QToolButtons and also the arrow indicator is more
//   visible
// * Height of the items in QComboBox popups are a bit enlarged
//   Qt5 needs a special ItemDelegate as QStyle::sizeFromContents() isn't used for combobox popups
class VexoStyle : public QProxyStyle {
public:
    using QProxyStyle::QProxyStyle; // Inherit QProxyStyle constructors

    void setQComboBoxArrowPixmap(const QPixmap& pixmap)
    {
        m_qComboBoxArrowPixmap = pixmap;
    }

    void setQSplitterHighlightColor(const QColor& c)
    {
        m_qSplitterHighlightColor = c;
    }

    void drawControl(
            ControlElement elm, const QStyleOption* opt, QPainter* painter, const QWidget* widget
        ) const override
    {
        if (elm == QStyle::CE_Splitter)
            this->drawQSplitter(elm, opt, painter, widget);
        else
            QProxyStyle::drawControl(elm, opt, painter, widget);
    }

    void drawComplexControl(
            ComplexControl ctrl, const QStyleOptionComplex* opt, QPainter* painter, const QWidget* widget
        ) const override
    {
        if (ctrl == QStyle::CC_ComboBox && hasHeaderQComboBoxMark(widget))
            this->drawHeaderQComboBox(opt, painter, widget);
        else
            QProxyStyle::drawComplexControl(ctrl, opt, painter, widget);
    }

    QSize sizeFromContents(
            ContentsType type, const QStyleOption* opt, const QSize& size, const QWidget* widget
        ) const override
    {
        QSize sizeResult = QProxyStyle::sizeFromContents(type, opt, size, widget);
        if (type == CT_ItemViewItem) {
            auto comboBox = findQComboBoxParent(widget);
            if (comboBox)
                setComboBoxViewItemHeightHint(comboBox, &sizeResult);
        }

        return sizeResult;
    }

    void polish(QWidget* widget) override
    {
        QProxyStyle::polish(widget);
        if (qobject_cast<QSplitter*>(widget) || qobject_cast<QSplitterHandle*>(widget)) {
            widget->setMouseTracking(true);
            widget->setAttribute(Qt::WA_Hover, true);
        }

#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
        // Asking QComboBox for its delegate constructs the entire popup.
        // Wait until Qt actually creates its list view.
        if (auto view = qobject_cast<QAbstractItemView*>(widget)) {
            if (findQComboBoxParent(view) && !dynamic_cast<ComboBoxItemDelegate*>(view->itemDelegate()))
                view->setItemDelegate(new ComboBoxItemDelegate(view));
        }
#endif
    }

    static void markAsHeaderQComboBox(QComboBox* cb)
    {
        cb->setProperty("vexo_isHeaderComboBox", true);
    }

    static bool hasHeaderQComboBoxMark(const QWidget* widget)
    {
        if (widget) {
            const QVariant v = widget->property("vexo_isHeaderComboBox");
            return !v.isNull() ? v.toBool() : false;
        }

        return false;
    }

    static void setComboBoxViewItemHeightHint(const QComboBox* cb, QSize* sizeHint)
    {
        if (cb && sizeHint) {
            const double f = hasHeaderQComboBoxMark(cb) ? 1.5 : 1.25;
            sizeHint->setHeight(sizeHint->height() * f);
        }
    }

private:
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    class ComboBoxItemDelegate : public QStyledItemDelegate {
    public:
        using QStyledItemDelegate::QStyledItemDelegate; // Inherit QStyledItemDelegate constructors

        QSize sizeHint(const QStyleOptionViewItem& option, const QModelIndex& index) const override
        {
            QSize size = QStyledItemDelegate::sizeHint(option, index);
            setComboBoxViewItemHeightHint(VexoStyle::findQComboBoxParent(option.widget), &size);
            return size;
        }
    };
#endif

    static QComboBox* findQComboBoxParent(const QWidget* widget)
    {
        QWidget* it = widget ? widget->parentWidget() : nullptr;
        while (it) {
            auto comboBox = qobject_cast<QComboBox*>(it);
            if (comboBox)
                return comboBox;
            else
                it = it->parentWidget();
        }

        return nullptr;
    }

    void drawQSplitter(
            ControlElement elm, const QStyleOption* opt, QPainter* painter, const QWidget* widget
        ) const
    {
        QProxyStyle::drawControl(elm, opt, painter, widget);
        if (opt && opt->state.testFlag(QStyle::State_MouseOver) && m_qSplitterHighlightColor.isValid())
            painter->fillRect(opt->rect, m_qSplitterHighlightColor);
    }

    void drawHeaderQComboBox(
            const QStyleOptionComplex* option, QPainter* painter, const QWidget* widget
        ) const
    {
        if (
            option->state.testFlag(QStyle::State_Enabled)
            && option->state.testFlag(QStyle::State_Active)
            && option->state.testFlag(QStyle::State_MouseOver)
            )
        {
            QStyleOptionToolButton optsBtn;
            optsBtn.initFrom(widget);
            optsBtn.features = QStyleOptionToolButton::None;
            optsBtn.toolButtonStyle = Qt::ToolButtonIconOnly;
            if (option->state.testFlag(QStyle::State_On))
                optsBtn.state |= QStyle::State_On;

            this->drawPrimitive(QStyle::PE_PanelButtonTool, &optsBtn, painter, widget);
        }

        const QRect arrowRect = this->subControlRect(QStyle::CC_ComboBox, option, QStyle::SC_ComboBoxArrow, widget);
        const QRect arrowPixmapRect(
            arrowRect.left() + arrowRect.width() / 2 - (m_qComboBoxArrowPixmap.width() / 2),
            arrowRect.top() + arrowRect.height() / 2 - (m_qComboBoxArrowPixmap.height() / 2),
            m_qComboBoxArrowPixmap.width(),
            m_qComboBoxArrowPixmap.height()
        );
        painter->drawPixmap(arrowPixmapRect, m_qComboBoxArrowPixmap);
    }

    QPixmap m_qComboBoxArrowPixmap;
    QColor m_qSplitterHighlightColor;
};

QColor alphaChanged(const QColor& c, int alpha)
{
    QColor n = c;
    n.setAlpha(alpha);
    return n;
}

QPixmap invertedPixmap(const QPixmap& pix)
{
    QImage img = pix.toImage();
    img.invertPixels();
    return QPixmap::fromImage(img);
}

QPixmap tintedPixmap(const QPixmap& pix, const QColor& color)
{
    QPixmap tinted = pix;
    if (tinted.isNull())
        return tinted;

    QPainter painter(&tinted);
    painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
    painter.fillRect(tinted.rect(), color);
    return tinted;
}

QString iconFileName(Theme::Icon icn)
{
    switch (icn) {
    case Theme::Icon::AddFile: return "add-file.svg";
    case Theme::Icon::File: return "file.svg";
    case Theme::Icon::OpenFiles: return "open-files.svg";
    case Theme::Icon::Import: return "import.svg";
    case Theme::Icon::Edit: return "edit.svg";
    case Theme::Icon::Export: return "export.svg";
    case Theme::Icon::Expand: return "expand.svg";
    case Theme::Icon::Cross: return "cross.svg";
    case Theme::Icon::Grid: return "grid.svg";
    case Theme::Icon::Link: return "link.svg";
    case Theme::Icon::Back: return "back.svg";
    case Theme::Icon::Next: return "next.svg";
    case Theme::Icon::Multiple: return "multiple.svg";
    case Theme::Icon::Camera: return "camera.svg";
    case Theme::Icon::LeftSidebar: return "left-sidebar.svg";
    case Theme::Icon::BackSquare: return "back-square.svg";
    case Theme::Icon::IndicatorDown: return "indicator-down_8.png";
    case Theme::Icon::Reload: return "reload.svg";
    case Theme::Icon::Stop: return "stop.svg";
    case Theme::Icon::Gear: return "gear.svg";
    case Theme::Icon::ZoomIn: return "zoom-in.svg";
    case Theme::Icon::ZoomOut: return "zoom-out.svg";
    case Theme::Icon::ClipPlane: return "clip-plane.svg";
    case Theme::Icon::Measure: return "measure.svg";
    case Theme::Icon::View3dIso: return "view-iso.svg";
    case Theme::Icon::View3dLeft: return "view-left.svg";
    case Theme::Icon::View3dRight: return "view-right.svg";
    case Theme::Icon::View3dTop: return "view-top.svg";
    case Theme::Icon::View3dBottom: return "view-bottom.svg";
    case Theme::Icon::View3dFront: return "view-front.svg";
    case Theme::Icon::View3dBack: return "view-back.svg";
    case Theme::Icon::VisibilityMenu: return "visibility-menu.svg";
    case Theme::Icon::VisibilityShowAll: return "visibility-show-all.svg";
    case Theme::Icon::VisibilityShowSelection: return "visibility-show-selection.svg";
    case Theme::Icon::VisibilityHideSelection: return "visibility-hide-selection.svg";
    case Theme::Icon::VisibilityShowSelectionOnly: return "visibility-show-selection-only.svg";
    case Theme::Icon::TurnClockwise: return "turn-cw.svg";
    case Theme::Icon::TurnCounterClockwise: return "turn-ccw.svg";
    case Theme::Icon::ItemMesh: return "item-mesh.svg";
    case Theme::Icon::ItemXde: return "item-xde.svg";
    case Theme::Icon::XdeAssembly: return "xde-assembly.svg";
    case Theme::Icon::XdeSimpleShape: return "xde-simple-shape.svg";
    }
    return {};
}

class ThemeClassic : public Theme {
public:
    bool isDark() const override
    {
        const QPalette appPalette = qApp->palette();
        return appPalette.color(QPalette::Window).lightness()
                < appPalette.color(QPalette::WindowText).lightness();
    }

    QColor color(Color role) const override
    {
        const QPalette appPalette = qApp->palette();
        switch (role) {
        case Theme::Color::Palette_Base:
            return appPalette.color(QPalette::Base);
        case Theme::Color::Palette_Window:
            return appPalette.color(QPalette::Window);
        case Theme::Color::Palette_Button:
        case Theme::Color::ButtonFlat_Background:
            return appPalette.color(QPalette::Button);
        case Theme::Color::ButtonView3d_Background: {
            return appPalette.color(QPalette::Button);
        }
        case Theme::Color::ButtonFlat_Hover:
            return appPalette.color(QPalette::Button).darker(110);
        case Theme::Color::ButtonFlat_Checked:
            return appPalette.color(QPalette::Button).darker(125);
        case Theme::Color::ButtonView3d_Hover:
        case Theme::Color::ButtonView3d_Checked:
            return QColor{65, 200, 250};
        case Theme::Color::Graphic3d_AspectFillArea:
            return QColor{128, 200, 255};
        case Theme::Color::View3d_BackgroundGradientStart:
            return QColor{128, 148, 255};
        case Theme::Color::View3d_BackgroundGradientEnd:
            return Qt::white;
        case Theme::Color::RubberBandView3d_Line:
            return QColor{65, 200, 250};
        case Theme::Color::RubberBandView3d_Fill:
            return QColor{65, 200, 250}.lighter();
        case Theme::Color::MessageIndicator_InfoBackground:
            return QColor{128, 200, 255};
        case Theme::Color::MessageIndicator_InfoText:
        case Theme::Color::MessageIndicator_ErrorText:
            return appPalette.color(QPalette::WindowText);
        case Theme::Color::MessageIndicator_ErrorBackground:
            return QColor{225, 127, 127, 140};
        case Theme::Color::Tooltip_Background:
            return appPalette.color(QPalette::ToolTipBase);
        case Theme::Color::Tooltip_Text:
            return appPalette.color(QPalette::ToolTipText);
        case Theme::Color::Tooltip_Border:
            return appPalette.color(QPalette::Mid);
        case Theme::Color::Panel_Border:
            return appPalette.color(QPalette::Mid);
        case Theme::Color::Viewport_HoverHighlight:
            return QColor{50, 138, 255};
        case Theme::Color::Status_Success:
            return QColor("#0f766e");
        case Theme::Color::Status_Warning:
            return QColor("#b45309");
        case Theme::Color::InterfaceIcon_Primary:
            return appPalette.color(QPalette::ButtonText);
        case Theme::Color::InterfaceIcon_Accent:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::HomeCard_Background:
        case Theme::Color::HomeCard_OpenBackground:
            return appPalette.color(QPalette::Base);
        case Theme::Color::HomeCard_HoverBackground:
        case Theme::Color::HomeCard_OpenHoverBackground:
            return appPalette.color(QPalette::AlternateBase);
        case Theme::Color::HomeCard_Border:
            return appPalette.color(QPalette::Mid);
        case Theme::Color::HomeCard_HoverBorder:
        case Theme::Color::HomeCard_OpenBorder:
        case Theme::Color::HomeCard_OpenHoverBorder:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::HomeCard_Title:
        case Theme::Color::HomeCard_OpenHint:
            return appPalette.color(QPalette::WindowText);
        case Theme::Color::HomeCard_Text:
            return appPalette.color(QPalette::WindowText);
        case Theme::Color::HomeCard_Accent:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::HomeCard_OpenIconBackground:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::HomeCard_OpenIconForeground:
            return appPalette.color(QPalette::HighlightedText);
        }
        return {};
    }

    const QIcon& icon(Icon icn) const override
    {
        auto it = m_mapIcon.find(icn);
        return it != m_mapIcon.cend() ? it->second : nullQIcon();
    }

    void setup() override
    {
        const QString icnBasePath = ":/images/themes/classic/";
        for (const Icon icn : MetaEnum::values<Theme::Icon>()) {
            const QString icnFileName = iconFileName(icn);
            m_mapIcon.emplace(icn, QIcon(QPixmap(icnBasePath + icnFileName)));
        }

        auto vexoStyle = new VexoStyle(qApp->style());
        vexoStyle->setQComboBoxArrowPixmap(QPixmap(":/images/themes/classic/indicator-down_8.png"));
        const QColor windowColor = qApp->palette().color(QPalette::Window);
        vexoStyle->setQSplitterHighlightColor(alphaChanged(windowColor.darker(120), 150));
        qApp->setStyle(vexoStyle);
    }

    void setupHeaderComboBox(QComboBox* cb) override
    {
        VexoStyle::markAsHeaderQComboBox(cb);
    }

private:
    std::unordered_map<Theme::Icon, QIcon> m_mapIcon;
};

// Both studio themes share Fusion. Replacing it after changing the sheet
// would force another full polish of every widget, including hidden editors.
VexoStyle* studioStyle()
{
    static QPointer<VexoStyle> style;
    if (!style) {
        style = new VexoStyle(QStyleFactory::create("Fusion"));
        qApp->setStyle(style);
        qApp->setFont(QFont(QStringLiteral("Microsoft YaHei UI"), 9));
        qApp->setEffectEnabled(Qt::UI_AnimateCombo, false);
    }
    return style;
}

void applyStudioStyleSheet(bool light)
{
    QFile base(":/studio.qss");
    if (!base.open(QIODevice::ReadOnly))
        return;

    QString css = QString::fromUtf8(base.readAll());
    if (light) {
        QFile colors(":/studio-light.qss");
        if (colors.open(QIODevice::ReadOnly))
            css += '\n' + QString::fromUtf8(colors.readAll());
    }
    qApp->setStyleSheet(css);
}

class ThemeDark : public Theme {
public:
    bool isDark() const override
    {
        return true;
    }

    QColor color(Color role) const override
    {
        const QPalette appPalette = qApp->palette();
        switch (role) {
        case Theme::Color::Palette_Base:
            return appPalette.color(QPalette::Base);
        case Theme::Color::Palette_Window:
            return appPalette.color(QPalette::Window);
        case Theme::Color::Palette_Button:
        case Theme::Color::ButtonFlat_Background:
            return appPalette.color(QPalette::Button);
        case Theme::Color::ButtonFlat_Hover:
            return appPalette.color(QPalette::Button).darker(110);
        case Theme::Color::ButtonFlat_Checked:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::ButtonView3d_Background:
            return appPalette.color(QPalette::Button).lighter(125);
        case Theme::Color::ButtonView3d_Hover:
            return appPalette.color(QPalette::Button).lighter(160);
        case Theme::Color::ButtonView3d_Checked:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::Graphic3d_AspectFillArea:
            return QColor("#89bffa");
        case Theme::Color::View3d_BackgroundGradientStart:
            return QColor{29, 35, 45};
        case Theme::Color::View3d_BackgroundGradientEnd:
            return QColor{61, 72, 85};
        case Theme::Color::RubberBandView3d_Line:
            return appPalette.color(QPalette::Highlight);
        case Theme::Color::RubberBandView3d_Fill:
            return appPalette.color(QPalette::Highlight).lighter();
        case Theme::Color::MessageIndicator_InfoBackground:
            return QColor("#20433f");
        case Theme::Color::MessageIndicator_InfoText:
            return QColor("#a1f1df");
        case Theme::Color::MessageIndicator_ErrorText:
            return QColor("#ffcbc1");
        case Theme::Color::MessageIndicator_ErrorBackground:
            return QColor("#572e35");
        case Theme::Color::Tooltip_Background:
            return QColor("#101319");
        case Theme::Color::Tooltip_Text:
            return QColor("#ffffff");
        case Theme::Color::Tooltip_Border:
            return QColor("#404952");
        case Theme::Color::Panel_Border:
            return QColor("#414955");
        case Theme::Color::Viewport_HoverHighlight:
            return QColor("#328aff");
        case Theme::Color::Status_Success:
            return QColor("#15a693");
        case Theme::Color::Status_Warning:
            return QColor("#da9029");
        case Theme::Color::InterfaceIcon_Primary:
            return QColor("#dce3ec");
        case Theme::Color::InterfaceIcon_Accent:
            return QColor("#74e4ce");
        case Theme::Color::HomeCard_Background:
            return QColor("#202731");
        case Theme::Color::HomeCard_HoverBackground:
            return QColor("#293744");
        case Theme::Color::HomeCard_OpenBackground:
            return QColor("#192e30");
        case Theme::Color::HomeCard_OpenHoverBackground:
            return QColor("#21413f");
        case Theme::Color::HomeCard_Border:
            return QColor("#36414e");
        case Theme::Color::HomeCard_HoverBorder:
            return QColor("#65dec7");
        case Theme::Color::HomeCard_OpenBorder:
            return QColor("#43776f");
        case Theme::Color::HomeCard_OpenHoverBorder:
            return QColor("#65dec7");
        case Theme::Color::HomeCard_Title:
            return QColor("#edf2f8");
        case Theme::Color::HomeCard_Text:
            return QColor("#a6b5c7");
        case Theme::Color::HomeCard_Accent:
            return QColor("#79d8c7");
        case Theme::Color::HomeCard_OpenHint:
            return QColor("#a9c6c4");
        case Theme::Color::HomeCard_OpenIconBackground:
            return QColor("#27504d");
        case Theme::Color::HomeCard_OpenIconForeground:
            return QColor("#7ce7d2");
        }
        return {};
    }

    const QIcon& icon(Icon icn) const override
    {
        auto it = m_mapIcon.find(icn);
        return it != m_mapIcon.cend() ? it->second : nullQIcon();
    }

    void prepareIcons() override
    {
        if (!m_mapIcon.empty())
            return;
        auto fnIsNeutralIcon = [](Icon icn) {
            return icn == Icon::AddFile || icn == Icon::OpenFiles || icn == Icon::Stop;
        };
        for (Icon icn : MetaEnum::values<Theme::Icon>()) {
            const QString icnFileName = iconFileName(icn);
            const QString icnBasePath =
                    !fnIsNeutralIcon(icn) ?
                        ":/images/themes/dark/" :
                        ":/images/themes/classic/"
                ;
            QPixmap pix(icnBasePath + icnFileName);
            if (!fnIsNeutralIcon(icn)) {
                const bool invertColors = icn != Icon::XdeAssembly && icn != Icon::XdeSimpleShape;
                if (invertColors)
                    pix = invertedPixmap(pix);
            }

            m_mapIcon.emplace(icn, pix);
        }
    }

    void setup() override
    {
        prepareIcons();
        QPalette p = qApp->palette();
        p.setColor(QPalette::Base, QColor("#191e26"));
        p.setColor(QPalette::AlternateBase, QColor("#1e252f"));
        p.setColor(QPalette::Window, QColor("#151a21"));
        p.setColor(QPalette::Button, QColor("#293440"));
        p.setColor(QPalette::Text, Qt::white);
        p.setColor(QPalette::ButtonText, Qt::white);
        p.setColor(QPalette::WindowText, Qt::white);
        p.setColor(QPalette::PlaceholderText, QColor("#9baabc"));
        p.setColor(QPalette::Highlight, QColor{37, 139, 131});
        p.setColor(QPalette::HighlightedText, Qt::white);
        const QColor linkColor("#75daca");
        p.setColor(QPalette::Link, linkColor);
        p.setColor(QPalette::LinkVisited, linkColor);

        const QColor disabledGray{40, 40, 40}; // #282828
        const QColor disabledTextGray{128, 128, 128}; // #808080
        p.setColor(QPalette::Disabled, QPalette::Window, disabledGray);
        p.setColor(QPalette::Disabled, QPalette::Base, disabledGray);
        p.setColor(QPalette::Disabled, QPalette::AlternateBase, disabledGray);
        p.setColor(QPalette::Disabled, QPalette::Button, disabledGray);
        p.setColor(QPalette::Disabled, QPalette::Text, disabledTextGray);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledTextGray);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabledTextGray);
        qApp->setPalette(p);

        auto vexoStyle = studioStyle();
        vexoStyle->setQComboBoxArrowPixmap(QPixmap(":/images/themes/dark/indicator-down_8.png"));
        vexoStyle->setQSplitterHighlightColor(alphaChanged(p.color(QPalette::Button), 150));
        applyStudioStyleSheet(!isDark());
    }

    void setupHeaderComboBox(QComboBox* cb) override
    {
        VexoStyle::markAsHeaderQComboBox(cb);
    }

private:
    std::unordered_map<Theme::Icon, QIcon> m_mapIcon;
};

// Modern light appearance. It shares the Studio geometry and information
// hierarchy with ThemeDark, using cool porcelain surfaces, slate typography
// and a crisp cobalt accent with conventional soft-blue selection states.
class ThemeLight : public Theme {
public:
    bool isDark() const override
    {
        return false;
    }

    QColor color(Color role) const override
    {
        switch (role) {
        case Theme::Color::Palette_Base:
            return QColor("#ffffff");
        case Theme::Color::Palette_Window:
            return QColor("#f3f6fa");
        case Theme::Color::Palette_Button:
            return QColor("#e8eff7");
        case Theme::Color::ButtonFlat_Background:
            return QColor("#ffffff");
        case Theme::Color::ButtonFlat_Hover:
            return QColor("#e5effc");
        case Theme::Color::ButtonFlat_Checked:
            return QColor("#cfe2fb");
        case Theme::Color::ButtonView3d_Background:
            return QColor("#ffffff");
        case Theme::Color::ButtonView3d_Hover:
            return QColor("#e8f2ff");
        case Theme::Color::ButtonView3d_Checked:
            return QColor("#d3e5fb");
        case Theme::Color::Graphic3d_AspectFillArea:
            return QColor("#9ed2ff");
        case Theme::Color::View3d_BackgroundGradientStart:
            return QColor("#dbe8f2");
        case Theme::Color::View3d_BackgroundGradientEnd:
            return QColor("#f8fafc");
        case Theme::Color::RubberBandView3d_Line:
            return QColor("#2563eb");
        case Theme::Color::RubberBandView3d_Fill:
            return QColor("#60a5fa");
        case Theme::Color::MessageIndicator_InfoBackground:
            return QColor("#e0efff");
        case Theme::Color::MessageIndicator_InfoText:
            return QColor("#1e4f91");
        case Theme::Color::MessageIndicator_ErrorText:
            return QColor("#9f2d35");
        case Theme::Color::MessageIndicator_ErrorBackground:
            return QColor("#fde8e8");
        case Theme::Color::Tooltip_Background:
            return QColor("#ffffff");
        case Theme::Color::Tooltip_Text:
            return QColor("#182b3a");
        case Theme::Color::Tooltip_Border:
            return QColor("#cbd7e2");
        case Theme::Color::Panel_Border:
            return QColor("#d7e2eb");
        case Theme::Color::Viewport_HoverHighlight:
            return QColor("#2563eb");
        case Theme::Color::Status_Success:
            return QColor("#0f766e");
        case Theme::Color::Status_Warning:
            return QColor("#b45309");
        case Theme::Color::InterfaceIcon_Primary:
            return QColor("#3b5066");
        case Theme::Color::InterfaceIcon_Accent:
            return QColor("#2563eb");
        case Theme::Color::HomeCard_Background:
            return QColor("#ffffff");
        case Theme::Color::HomeCard_HoverBackground:
            return QColor("#f5f9ff");
        case Theme::Color::HomeCard_OpenBackground:
            return QColor("#eef5ff");
        case Theme::Color::HomeCard_OpenHoverBackground:
            return QColor("#e0edff");
        case Theme::Color::HomeCard_Border:
            return QColor("#dce5ee");
        case Theme::Color::HomeCard_HoverBorder:
            return QColor("#3b82f6");
        case Theme::Color::HomeCard_OpenBorder:
            return QColor("#8bb8ec");
        case Theme::Color::HomeCard_OpenHoverBorder:
            return QColor("#2563eb");
        case Theme::Color::HomeCard_Title:
            return QColor("#172b3c");
        case Theme::Color::HomeCard_Text:
            return QColor("#64758a");
        case Theme::Color::HomeCard_Accent:
            return QColor("#1d5fc4");
        case Theme::Color::HomeCard_OpenHint:
            return QColor("#54708f");
        case Theme::Color::HomeCard_OpenIconBackground:
            return QColor("#d3e7fb");
        case Theme::Color::HomeCard_OpenIconForeground:
            return QColor("#1d4ed8");
        }
        return {};
    }

    const QIcon& icon(Icon icn) const override
    {
        auto it = m_mapIcon.find(icn);
        return it != m_mapIcon.cend() ? it->second : nullQIcon();
    }

    void prepareIcons() override
    {
        if (!m_mapIcon.empty())
            return;
        const auto usesClassicArtwork = [](Icon icn) {
            return icn == Icon::AddFile || icn == Icon::OpenFiles || icn == Icon::Stop;
        };
        for (Icon icn : MetaEnum::values<Theme::Icon>()) {
            const QString icnFileName = iconFileName(icn);
            const QString icnBasePath = usesClassicArtwork(icn)
                    ? QStringLiteral(":/images/themes/classic/")
                    : QStringLiteral(":/images/themes/dark/");
            QPixmap pix(icnBasePath + icnFileName);
            const bool coloredXdeIcon = icn == Icon::XdeAssembly || icn == Icon::XdeSimpleShape;
            if (!usesClassicArtwork(icn) && !coloredXdeIcon)
                pix = tintedPixmap(pix, color(Color::InterfaceIcon_Primary));
            m_mapIcon.emplace(icn, pix);
        }
    }

    void setup() override
    {
        prepareIcons();
        QPalette p = qApp->palette();
        p.setColor(QPalette::Window, QColor("#f3f6fa"));
        p.setColor(QPalette::WindowText, QColor("#172b3a"));
        p.setColor(QPalette::Base, QColor("#ffffff"));
        p.setColor(QPalette::AlternateBase, QColor("#f6f9fb"));
        p.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
        p.setColor(QPalette::ToolTipText, QColor("#172b3a"));
        p.setColor(QPalette::Text, QColor("#172b3a"));
        p.setColor(QPalette::Button, QColor("#e8eff7"));
        p.setColor(QPalette::ButtonText, QColor("#172b3a"));
        p.setColor(QPalette::BrightText, Qt::white);
        p.setColor(QPalette::PlaceholderText, QColor("#7b8b9c"));
        p.setColor(QPalette::Highlight, QColor("#2563eb"));
        p.setColor(QPalette::HighlightedText, Qt::white);
        p.setColor(QPalette::Link, QColor("#1d5fc4"));
        p.setColor(QPalette::LinkVisited, QColor("#1d5fc4"));
        p.setColor(QPalette::Light, Qt::white);
        p.setColor(QPalette::Midlight, QColor("#edf2f7"));
        p.setColor(QPalette::Mid, QColor("#cbd5e1"));
        p.setColor(QPalette::Dark, QColor("#94a3b8"));
        p.setColor(QPalette::Shadow, QColor("#64748b"));

        const QColor disabledSurface("#eff3f7");
        const QColor disabledInk("#96a4b3");
        p.setColor(QPalette::Disabled, QPalette::Window, disabledSurface);
        p.setColor(QPalette::Disabled, QPalette::Base, disabledSurface);
        p.setColor(QPalette::Disabled, QPalette::AlternateBase, disabledSurface);
        p.setColor(QPalette::Disabled, QPalette::Button, disabledSurface);
        p.setColor(QPalette::Disabled, QPalette::Text, disabledInk);
        p.setColor(QPalette::Disabled, QPalette::ButtonText, disabledInk);
        p.setColor(QPalette::Disabled, QPalette::WindowText, disabledInk);
        p.setColor(QPalette::Disabled, QPalette::Highlight, QColor("#cbd5e1"));
        p.setColor(QPalette::Disabled, QPalette::HighlightedText, QColor("#64748b"));
        qApp->setPalette(p);

        auto vexoStyle = studioStyle();
        vexoStyle->setQComboBoxArrowPixmap(
                    tintedPixmap(QPixmap(":/images/themes/classic/indicator-down_8.png"),
                                 QColor("#506478")));
        QColor splitterHighlight("#6ea8e8");
        splitterHighlight.setAlpha(170);
        vexoStyle->setQSplitterHighlightColor(splitterHighlight);
        applyStudioStyleSheet(!isDark());
    }

    void setupHeaderComboBox(QComboBox* cb) override
    {
        VexoStyle::markAsHeaderQComboBox(cb);
    }

private:
    std::unordered_map<Theme::Icon, QIcon> m_mapIcon;
};

} // namespace

QIcon Theme::interfaceIcon(const QString& resourcePath, bool checkable) const
{
    const auto key = qMakePair(resourcePath, checkable);
    auto it = m_interfaceIcons.constFind(key);
    if (it != m_interfaceIcons.cend())
        return it.value();

    const QIcon source(resourcePath);
    const QString checkedPath = QStringLiteral(":/images/menu/checked.svg");
    if (isDark()) {
        QIcon icon = source;
        if (checkable)
            icon.addFile(checkedPath, QSize(), QIcon::Normal, QIcon::On);
        m_interfaceIcons.insert(key, icon);
        return icon;
    }

    QIcon result;
    const auto addState = [&result](const QIcon& sourceIcon, QIcon::State state, const QColor& ink) {
        // Add the common toolbar/menu sizes explicitly so HiDPI displays get
        // crisp pixmaps rather than an upscaled single raster.
        for (int size : { 16, 18, 20, 24, 27, 32, 36, 48, 64 }) {
            const QPixmap pix = sourceIcon.pixmap(size, size);
            if (pix.isNull())
                continue;
            result.addPixmap(tintedPixmap(pix, ink), QIcon::Normal, state);
        }
    };
    addState(source, QIcon::Off, color(Color::InterfaceIcon_Primary));
    if (checkable)
        addState(QIcon(checkedPath), QIcon::On, color(Color::InterfaceIcon_Accent));
    m_interfaceIcons.insert(key, result);
    return result;
}

void Theme::prepareInterfaceIconsFrom(const Theme& source)
{
    for (auto it = source.m_interfaceIcons.cbegin(); it != source.m_interfaceIcons.cend(); ++it)
        interfaceIcon(it.key().first, it.key().second);
}

void Theme::refreshIconsFrom(const Theme& previous) const
{
    QHash<qint64, QIcon> replacements;
    for (int i = int(Icon::AddFile); i <= int(Icon::XdeSimpleShape); ++i) {
        const auto role = Icon(i);
        if (!previous.icon(role).isNull())
            replacements.insert(previous.icon(role).cacheKey(), icon(role));
    }
    for (auto it = previous.m_interfaceIcons.cbegin(); it != previous.m_interfaceIcons.cend(); ++it)
        replacements.insert(it.value().cacheKey(), interfaceIcon(it.key().first, it.key().second));

    const auto refresh = [&](auto* target) {
        const auto it = replacements.constFind(target->icon().cacheKey());
        if (it != replacements.cend())
            target->setIcon(it.value());
    };
    for (auto widget : QApplication::allWidgets()) {
        if (auto button = qobject_cast<QAbstractButton*>(widget))
            refresh(button);
        for (auto action : widget->actions())
            refresh(action);
    }
}

QIcon liveThemeIcon(Theme::Icon role)
{
    // Resolve only visible items at paint time, even for large assemblies.
    class Engine final : public QIconEngine {
    public:
        explicit Engine(Theme::Icon role) : m_role(role) {}
        QIconEngine* clone() const override { return new Engine(m_role); }
        void paint(QPainter* painter, const QRect& rect, QIcon::Mode mode, QIcon::State state) override
        {
            vexoTheme()->icon(m_role).paint(painter, rect, Qt::AlignCenter, mode, state);
        }
        QPixmap pixmap(const QSize& size, QIcon::Mode mode, QIcon::State state) override
        {
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            return vexoTheme()->icon(m_role).pixmap(size, 1.0, mode, state);
#else
            return vexoTheme()->icon(m_role).pixmap(size, mode, state);
#endif
        }
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        QPixmap scaledPixmap(const QSize& size, QIcon::Mode mode, QIcon::State state, qreal scale) override
        {
            // Forward the target window's scale instead of applying the screen scale again.
            // Before Qt 6.8 QIcon passed the physical size to the engine.
#if QT_VERSION < QT_VERSION_CHECK(6, 8, 0)
            const QSize logicalSize = size / scale;
#else
            const QSize logicalSize = size;
#endif
            return vexoTheme()->icon(m_role).pixmap(logicalSize, scale, mode, state);
        }
#endif
    private:
        Theme::Icon m_role;
    };
    static std::unordered_map<Theme::Icon, QIcon> icons;
    auto it = icons.find(role);
    if (it == icons.end())
        it = icons.emplace(role, QIcon(new Engine(role))).first;
    return it->second;
}

Theme* createTheme(const QString& key)
{
    if (key == "classic")
        return new ThemeClassic;

    if (key == "dark")
        return new ThemeDark;

    if (key == "light")
        return new ThemeLight;

    return nullptr;
}

} // namespace Vexo
