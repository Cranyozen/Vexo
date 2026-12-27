/****************************************************************************
** Copyright (c) 2016, Fougue SAS <https://www.fougue.pro>
** Modifications Copyright (c) 2026, Cranyozen
** SPDX-License-Identifier: BSD-2-Clause
****************************************************************************/

#pragma once

#include "property_editor_factory.h"
#include "../base/settings.h"
#include <QtCore/QVariant>
#include <QtWidgets/QDialog>
#include <memory>
#include <unordered_map>

namespace Vexo {

class Ui_DialogOptions;
class FileAssociations;

// Provides a dialog to edit Settings(options) and exchange with INI file
class DialogOptions : public QDialog {
    Q_OBJECT
public:
    DialogOptions(Settings* settings, QWidget* parent = nullptr);
    ~DialogOptions();

    IPropertyEditorFactory* editorFactory() const { return m_editorFactory.get(); }
    void setPropertyEditorFactory(std::unique_ptr<IPropertyEditorFactory> editorFactory);

private:
    FileAssociations* m_associations = nullptr;
    QWidget* createEditor(Property* property, QWidget* parentWidget) const;
    void syncEditor(QWidget* editor);

    void loadFromFile();
    void saveAs();
    void cancelChanges();

    void handleTreeViewButtonClick_restoreDefaults(const QModelIndex& index);

    std::unique_ptr<Ui_DialogOptions> m_ui;
    std::unique_ptr<IPropertyEditorFactory> m_editorFactory;
    std::unordered_map<const Property*, QWidget*> m_mapSettingEditor;
    std::unordered_map<Property*, Settings::Variant> m_mapSettingInitialValue;
    Settings* m_settings = nullptr;
    SignalConnectionHandle m_connSettingsAboutToChange;
    SignalConnectionHandle m_connSettingsChanged;
    SignalConnectionHandle m_connSettingsEnabled;
};

} // namespace Vexo
