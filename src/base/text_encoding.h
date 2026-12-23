#pragma once

#include <istream>
#include <string_view>

namespace Vexo::IO {

inline constexpr std::string_view utf8Bom = "\xef\xbb\xbf";

inline bool skipUtf8Bom(std::istream& input)
{
    if (input.peek() != 0xef)
        return false;

    const auto start = input.tellg();
    char prefix[3];
    if (input.read(prefix, 3) && std::string_view(prefix, 3) == utf8Bom)
        return true;

    input.clear();
    input.seekg(start);
    return false;
}

enum class TextEncoding { Utf8, Gb, Ansi };

inline TextEncoding detectTextEncoding(std::istream& input)
{
    // Check both candidates in one pass. ASCII and ambiguous input prefer UTF-8.
    bool utf8 = true;
    int remaining = 0;
    unsigned low = 0x80, high = 0xbf;
    bool gb = true, trail = false;
    char buffer[32768];
    bool first = true;
    while (input.read(buffer, sizeof(buffer)) || input.gcount()) {
        const auto bytes = reinterpret_cast<const unsigned char*>(buffer);
        if (first && std::string_view(buffer, input.gcount()).substr(0, 3) == utf8Bom)
            return TextEncoding::Utf8;

        first = false;
        for (std::streamsize i = 0; i < input.gcount(); ++i) {
            const unsigned c = bytes[i];
            if (c < 0x80 && !remaining && !trail)
                continue;

            if (gb) {
                if (trail) {
                    gb = c >= 0x40 && c <= 0xfe && c != 0x7f;
                    trail = false;
                }
                else if (c >= 0x80) {
                    gb = c >= 0x81 && c <= 0xfe;
                    trail = gb;
                }
            }

            if (utf8) {
                if (remaining) {
                    utf8 = c >= low && c <= high;
                    --remaining;
                    low = 0x80;
                    high = 0xbf;
                }
                else if (c >= 0x80) {
                    utf8 = c >= 0xc2 && c <= 0xf4;
                    remaining = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
                    // Exclude overlong sequences, surrogates and values above U+10FFFF.
                    if (c == 0xe0) low = 0xa0;
                    if (c == 0xed) high = 0x9f;
                    if (c == 0xf0) low = 0x90;
                    if (c == 0xf4) high = 0x8f;
                }
            }

            if (!gb && !utf8)
                return TextEncoding::Ansi;
        }
    }

    if (utf8 && !remaining)
        return TextEncoding::Utf8;

    return gb && !trail ? TextEncoding::Gb : TextEncoding::Ansi;
}

} // namespace Vexo::IO
