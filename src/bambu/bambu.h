#pragma once
#include <string>
#include <functional>
namespace Vexo::IO {
// The temporary archive exists only during read(). Original paths stay in the document.
bool withModelArchive(const std::string& path, const std::function<void(const std::string&)>& read,
                      std::string& error);
}
