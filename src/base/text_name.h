#pragma once

#include "string_conv.h"
#include "text_encoding.h"
#include "tkernel_utils.h"
#include <Resource_Unicode.hxx>
#include <sstream>
#include <algorithm>

namespace Vexo::IO {

// Assimp returns UTF-8 in normal operation. Only recover legacy byte strings.
inline std::string decodeTextName(const std::string& name)
{
#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 4, 0)
    if (std::all_of(name.begin(), name.end(), [](unsigned char c) { return c < 0x80; }))
        return name;

    std::istringstream input(name);
    const auto encoding = detectTextEncoding(input);
    if (encoding == TextEncoding::Utf8)
        return name;

#if OCC_VERSION_HEX >= OCC_VERSION_CHECK(7, 5, 0)
    const auto format = encoding == TextEncoding::Gb ? Resource_FormatType_GBK : Resource_FormatType_CP1252;
#else
    if (encoding != TextEncoding::Gb)
        return name;
    const auto format = Resource_FormatType_GB;
#endif
    TCollection_ExtendedString decoded;
    Resource_Unicode::ConvertFormatToUnicode(format, name.c_str(), decoded);
    if (!decoded.IsEmpty())
        return to_stdString(decoded);
#endif
    return name;
}

} // namespace Vexo::IO
