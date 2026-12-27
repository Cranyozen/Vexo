/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "io_format.h"

namespace Vexo { class PropertyGroup; }

namespace Vexo::IO {

// Abstract mechanism to provide reader/writer parameters for a format
class ParametersProvider {
public:
    virtual ~ParametersProvider() = default;
    virtual const PropertyGroup* findReaderParameters(Format format) const = 0;
    virtual const PropertyGroup* findWriterParameters(Format format) const = 0;
};

} // namespace Vexo::IO
