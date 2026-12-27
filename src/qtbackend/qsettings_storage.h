/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "../base/settings.h"

#include <QtCore/QSettings>

namespace Vexo {

// Provides QSettings backend for application settings storage
class QSettingsStorage : public Settings::Storage {
public:
    QSettingsStorage() = default;
    QSettingsStorage(const QString& fileName, QSettings::Format format);

    bool contains(std::string_view key) const override;
    Settings::Variant value(std::string_view key) const override;
    void setValue(std::string_view key, const Settings::Variant& value) override;
    void sync() override;

    const QSettings& get() const { return m_storage; }

private:
    QSettings m_storage;
};

} // namespace Vexo
