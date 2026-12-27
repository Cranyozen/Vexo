/****************************************************************************
+** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
+** Modifications Copyright (c) 2026, Cranyozen
+** All rights reserved.
+** See license at https://github.com/fougue/mayo/blob/master/LICENSE.txt
+****************************************************************************/

#include "../base/global.h"

#ifdef VEXO_OS_WINDOWS
#  include <windows.h>
#endif

#include "../base/occ_handle.h"

#include <Graphic3d_GraphicDriver.hxx>
#if defined(VEXO_OS_WINDOWS)
#  include <WNT_WClass.hxx>
#  include <WNT_Window.hxx>
#elif defined(VEXO_OS_MAC)
#  include <Cocoa_Window.hxx>
#elif defined(VEXO_OS_ANDROID) || defined(VEXO_USE_EGL)
#  include <Aspect_NeutralWindow.hxx>
#else
#  include <Aspect_DisplayConnection.hxx>
#  include <Xw_Window.hxx>
#endif

namespace Vexo {

OccHandle<Aspect_Window> graphicsCreateVirtualWindow(
        [[maybe_unused]]const OccHandle<Graphic3d_GraphicDriver>& gfxDriver, int wndWidth, int wndHeight
    )
{
#if defined(VEXO_OS_WINDOWS)
    // Create a "virtual" WNT window being a pure WNT window redefined to be never shown
    static OccHandle<WNT_WClass> wClass;
    if (wClass.IsNull()) {
        auto cursor = LoadCursor(NULL, IDC_ARROW);
        wClass = new WNT_WClass("GW3D_Class", nullptr, CS_VREDRAW | CS_HREDRAW, 0, 0, cursor);
    }

    auto wnd = new WNT_Window("", wClass, WS_POPUP, 0, 0, wndWidth, wndHeight, Quantity_NOC_BLACK);
#elif defined(VEXO_OS_MAC)
    auto wnd = new Cocoa_Window("", 0, 0, wndWidth, wndHeight);
#elif defined(VEXO_OS_ANDROID) || defined(VEXO_USE_EGL)
    auto wnd = new Aspect_NeutralWindow;
    wnd->SetSize(wndWidth, wndHeight);
#else
    auto displayConn = gfxDriver->GetDisplayConnection();
    auto wnd = new Xw_Window(displayConn, "", 0, 0, wndWidth, wndHeight);
#endif

    wnd->SetVirtual(true);
    return wnd;
}

} // namespace Vexo
