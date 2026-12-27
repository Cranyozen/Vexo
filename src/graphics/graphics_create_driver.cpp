/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "graphics_utils.h"

#ifndef VEXO_USE_EGL
#  include <Aspect_DisplayConnection.hxx>
#  include <OpenGl_GraphicDriver.hxx>
#else
#  include <Graphic3d_GraphicDriver.hxx>
#endif
#include <functional>

namespace Vexo {

using FunctionCreateGraphicsDriver = std::function<OccHandle<Graphic3d_GraphicDriver>()>;

static FunctionCreateGraphicsDriver& getFunctionCreateGraphicsDriver()
{
#ifdef VEXO_USE_EGL
    static FunctionCreateGraphicsDriver fn = &graphicsCreateHeadlessDriver;
#else
    static FunctionCreateGraphicsDriver fn = []{
        return makeOccHandle<OpenGl_GraphicDriver>(new Aspect_DisplayConnection);
    };
#endif
    return fn;
}

void setFunctionCreateGraphicsDriver(FunctionCreateGraphicsDriver fn)
{
    getFunctionCreateGraphicsDriver() = std::move(fn);
}

OccHandle<Graphic3d_GraphicDriver> graphicsCreateDriver()
{
    const auto& fn = getFunctionCreateGraphicsDriver();
    if (fn)
        return fn();

    return {};
}

} // namespace Vexo
