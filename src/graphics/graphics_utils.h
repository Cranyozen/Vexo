/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/occ_handle.h"

#include <Aspect_HatchStyle.hxx>
#include <Bnd_Box.hxx>
#include <Graphic3d_Vec2.hxx>
#include <Quantity_Color.hxx>

class Aspect_Grid;
class Graphic3d_GraphicDriver;
class Aspect_Window;
class AIS_InteractiveContext;
class AIS_InteractiveObject;
class AIS_ConnectedInteractive;
class Graphic3d_ClipPlane;
class Image_PixMap;
class V3d_View;
class V3d_Viewer;
class TopLoc_Location;
class gp_Dir;

namespace Vexo {

#ifdef VEXO_USE_EGL
OccHandle<Graphic3d_GraphicDriver> graphicsCreateHeadlessDriver();
#endif

OccHandle<Aspect_Window> graphicsCreateVirtualWindow(
        const OccHandle<Graphic3d_GraphicDriver>& driver, int width, int height);

struct GraphicsUtils {

    struct AspectGridColors {
        Quantity_Color base;
        Quantity_Color tenth;
    };

    static void V3dView_fitAll(const OccHandle<V3d_View>& view);
    static void V3dView_fitAll(const OccHandle<V3d_View>& view, const Bnd_Box& bndBox);
    static bool V3dView_hasClipPlane(const OccHandle<V3d_View>& view, const OccHandle<Graphic3d_ClipPlane>& plane);
    static gp_Pnt V3dView_to3dPosition(const OccHandle<V3d_View>& view, double x, double y);

    static bool V3dViewer_isGridActive(const OccHandle<V3d_Viewer>& viewer);
    static OccHandle<Aspect_Grid> V3dViewer_grid(const OccHandle<V3d_Viewer>& viewer);
    static AspectGridColors V3dViewer_gridColors(const OccHandle<V3d_Viewer>& viewer);
    static void V3dViewer_setGridColors(const OccHandle<V3d_Viewer>& viewer, const AspectGridColors& colors);

    static void AisContext_eraseObject(
        const OccHandle<AIS_InteractiveContext>& context,
        const OccHandle<AIS_InteractiveObject>& object
    );
    static void AisContext_setObjectVisible(
        const OccHandle<AIS_InteractiveContext>& context,
        const OccHandle<AIS_InteractiveObject>& object,
        bool on
    );

    static AIS_InteractiveContext* AisObject_contextPtr(const OccHandle<AIS_InteractiveObject>& object);
    static bool AisObject_isVisible(const OccHandle<AIS_InteractiveObject>& object);
    static void AisObject_setVisible(const OccHandle<AIS_InteractiveObject>& object, bool on);
    static Bnd_Box AisObject_boundingBox(const OccHandle<AIS_InteractiveObject>& object);
    static OccHandle<AIS_ConnectedInteractive> AisObject_createConnected(
        const OccHandle<AIS_InteractiveObject>& object, const TopLoc_Location& location
    );

    static int AspectWindow_width(const OccHandle<Aspect_Window>& wnd);
    static int AspectWindow_height(const OccHandle<Aspect_Window>& wnd);
    static Graphic3d_Vec2i AspectWindow_size(const OccHandle<Aspect_Window>& wnd);

    static void Gfx3dClipPlane_setCappingHatch(
        const OccHandle<Graphic3d_ClipPlane>& plane, Aspect_HatchStyle hatch
    );
    static void Gfx3dClipPlane_setNormal(
        const OccHandle<Graphic3d_ClipPlane>& plane, const gp_Dir& n
    );
    static void Gfx3dClipPlane_setPosition(
        const OccHandle<Graphic3d_ClipPlane>& plane, double pos
    );

    static bool ImagePixmap_flipY(Image_PixMap& pixmap);

};

} // namespace Vexo
