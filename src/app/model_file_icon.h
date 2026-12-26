#pragma once
#include <QImage>

namespace Vexo {
QImage modelFileIcon(const QString& suffix, int size);
bool saveModelFileIcon(const QString& suffix, const QString& path);
}
