/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#include "signal.h"

namespace Vexo {

std::unique_ptr<ISignalThreadHelper> globalHelper;

void setGlobalSignalThreadHelper(std::unique_ptr<ISignalThreadHelper> helper)
{
    globalHelper = std::move(helper);
}

ISignalThreadHelper* getGlobalSignalThreadHelper()
{
    return globalHelper.get();
}

} // namespace Vexo
