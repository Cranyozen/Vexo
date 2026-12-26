#pragma once

#include <QWidget>
#include <QStringList>
class QTableWidget;
class QLabel;
class QPushButton;

namespace Vexo {
QString fileAssociationTitle();
class FileAssociations : public QWidget {
public:
    explicit FileAssociations(QWidget* parent);
    void reset();
private:
    void apply(bool makeDefault);
    void updateStatus();
    QTableWidget* m_table;
    QLabel* m_count;
    QPushButton* m_default;
    QLabel* m_feedback;
    QStringList m_initial;
};
}
