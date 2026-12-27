/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/occ_handle.h"
#include <AIS_InteractiveObject.hxx>

namespace Vexo {

using GraphicsObjectPtr = OccHandle<AIS_InteractiveObject>;
using GraphicsObjectSelectionMode = int;

} // namespace Vexo
