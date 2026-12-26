#pragma once
#include <QString>
#include <functional>
#include <string>

namespace Vexo::IO {
bool withZpac(const QString& source, const std::function<void(const std::string&)>& read,
              std::string& error);
}
