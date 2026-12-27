/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include <QtGui/QColor>
#include <QtGui/QIcon>
#include <QtGui/QPixmap>
#include <QtCore/QString>
#include <QHash>
class QComboBox;

namespace Vexo {

class Theme {
public:
    enum class Color {
        Palette_Base,
        Palette_Window,
        Palette_Button,
        ButtonFlat_Background,
        ButtonFlat_Hover,
        ButtonFlat_Checked,
        ButtonView3d_Background,
        ButtonView3d_Hover,
        ButtonView3d_Checked,
        Graphic3d_AspectFillArea,
        View3d_BackgroundGradientStart,
        View3d_BackgroundGradientEnd,
        RubberBandView3d_Line,
        RubberBandView3d_Fill,
        MessageIndicator_InfoBackground,
        MessageIndicator_InfoText,
        MessageIndicator_ErrorBackground,
        MessageIndicator_ErrorText,
        // Semantic colors used by custom-painted widgets
        Tooltip_Background,
        Tooltip_Text,
        Tooltip_Border,
        Panel_Border,
        Viewport_HoverHighlight,
        Status_Success,
        Status_Warning,
        InterfaceIcon_Primary,
        InterfaceIcon_Accent,
        HomeCard_Background,
        HomeCard_HoverBackground,
        HomeCard_OpenBackground,
        HomeCard_OpenHoverBackground,
        HomeCard_Border,
        HomeCard_HoverBorder,
        HomeCard_OpenBorder,
        HomeCard_OpenHoverBorder,
        HomeCard_Title,
        HomeCard_Text,
        HomeCard_Accent,
        HomeCard_OpenHint,
        HomeCard_OpenIconBackground,
        HomeCard_OpenIconForeground
    };

    enum class Icon {
        AddFile,
        File,
        OpenFiles,
        Import,
        Edit,
        Export,
        Expand,
        Cross,
        Link,
        Back, Next,
        Multiple,
        Camera,
        LeftSidebar,
        BackSquare,
        IndicatorDown,
        Reload,
        Stop,
        Gear,
        ZoomIn, ZoomOut,
        Grid, ClipPlane, Measure,
        View3dIso, View3dLeft, View3dRight, View3dTop, View3dBottom, View3dFront, View3dBack,
        VisibilityMenu, VisibilityShowAll, VisibilityShowSelection, VisibilityHideSelection, VisibilityShowSelectionOnly,
        TurnClockwise, TurnCounterClockwise,
        //
        ItemMesh, ItemXde,
        //
        XdeAssembly, XdeSimpleShape
    };

    virtual ~Theme() = default;

    virtual bool isDark() const = 0;
    virtual const QIcon& icon(Icon icn) const = 0;
    // Returns a resource icon adapted to the active appearance. Monochrome
    // menu/toolbar artwork is tinted for light surfaces; dark themes keep the
    // authored light-stroke resources.
    QIcon interfaceIcon(const QString& resourcePath, bool checkable = false) const;
    virtual QColor color(Color role) const = 0;

    void refreshIconsFrom(const Theme& previous) const;
    virtual void prepareIcons() {}
    void prepareInterfaceIconsFrom(const Theme& source);
    virtual void setup() = 0;
    virtual void setupHeaderComboBox(QComboBox* cb) = 0;

private:
    mutable QHash<QPair<QString, bool>, QIcon> m_interfaceIcons;

protected:
    Theme() = default;
    friend Theme* vexoTheme();
};

// For item views that retain icons across application style changes.
QIcon liveThemeIcon(Theme::Icon role);
Theme* createTheme(const QString& key);
Theme* vexoTheme();

} // namespace Vexo
