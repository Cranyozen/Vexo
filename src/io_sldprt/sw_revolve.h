// SPDX-License-Identifier: BSD-2-Clause
#pragma once
#include <TopoDS_Shape.hxx>
#include <vector>

namespace Vexo::IO::Sw {
using Buffer = std::vector<unsigned char>;
bool inflateRaw(unsigned char* out, unsigned long size, const unsigned char* in, unsigned long packed);
TopoDS_Shape readRevolution(const Buffer& partition);
}
