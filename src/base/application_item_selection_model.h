/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "application_item.h"
#include "signal.h"

#include <gsl/span>

namespace Vexo {

// Keeps track of the items selected in an Application object
class ApplicationItemSelectionModel {
public:
    gsl::span<const ApplicationItem> selectedItems() const;

    bool isSelected(const ApplicationItem& item);

    void add(const ApplicationItem& item);
    void add(gsl::span<ApplicationItem> vecItem);
    void remove(const ApplicationItem& item);
    void remove(gsl::span<ApplicationItem> vecItem);
//    void toggle(const ApplicationItem& item);
//    void toggle(gsl::span<ApplicationItem> item);

    void clear();

    Signal<gsl::span<const ApplicationItem>, gsl::span<const ApplicationItem>> signalChanged;

private:
    std::vector<ApplicationItem> m_vecSelectedItem;
};

} // namespace Vexo
