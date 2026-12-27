/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "tkernel_utils.h"
#include <Message_ProgressIndicator.hxx>

namespace Vexo {

class TaskProgress;

// Provides implementation of OpenCascade-based progress indicator around Vexo::TaskProgress
class OccProgressIndicator : public Message_ProgressIndicator {
public:
    explicit OccProgressIndicator(TaskProgress* progress);

    bool UserBreak() override;

#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0)
    void Show (const Message_ProgressScope& theScope, const bool isForce) override;
#else
    bool Show(const bool force) override;
#endif

private:
    TaskProgress* m_progress = nullptr;
    int m_lastProgress = -1;
};

} // namespace Vexo
