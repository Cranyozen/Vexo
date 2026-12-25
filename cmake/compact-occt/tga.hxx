// Included only in the compact OCCT image backend. TGA stores BGR(A) pixels.
#include <array>
#include <cstring>
#include <vector>

static bool loadTga(Image_AlienPixMap& image, const TCollection_AsciiString& name,
                    const Standard_Byte* data, size_t length)
{
    std::ifstream file;
    if (!data) {
        OSD_OpenStream(file, name.ToCString(), std::ios::in | std::ios::binary);
        if (!file)
            return false;
    }
    auto read = [&](void* dest, size_t count) {
        if (!data)
            return bool(file.read(static_cast<char*>(dest), count));
        if (count > length)
            return false;
        std::memcpy(dest, data, count);
        data += count;
        length -= count;
        return true;
    };
    using Byte = unsigned char;
    Byte h[18], id[255];
    if (!read(h, sizeof(h)) || !read(id, h[0]))
        return false;
    auto word = [](const Byte* p) { return unsigned(p[0]) | (unsigned(p[1]) << 8); };
    const unsigned width = word(h + 12), height = word(h + 14);
    const size_t pixels = size_t(width) * height;
    const bool rle = (h[2] & 8) != 0;
    const int type = h[2] & ~8;
    const bool indexed = type == 1, gray = type == 3;
    if (!pixels || pixels > 64u * 1024 * 1024 || (h[17] & 0xc0)
        || type < 1 || type > 3 || h[1] != int(indexed))
        return false;

    const int bits = indexed ? h[7] : h[16];
    if (gray ? (bits != 8 && bits != 16)
             : (bits != 15 && bits != 16 && bits != 24 && bits != 32))
        return false;
    if (indexed && h[16] != 8 && h[16] != 16)
        return false;
    const bool alpha = bits == 32 || (bits == 16 && (gray || (h[17] & 15)));
    using Color = std::array<Byte, 4>;
    auto readColor = [&](Color& c) {
        if (!read(c.data(), (bits + 7) / 8))
            return false;
        if (gray) {
            c[3] = bits == 16 ? c[1] : 255;
            c[1] = c[2] = c[0];
        } else if (bits <= 16) {
            const unsigned v = word(c.data());
            for (int i = 0; i < 3; ++i)
                c[i] = Byte(((v >> (5 * i)) & 31) * 255 / 31);
            c[3] = (v & 0x8000) ? 255 : 0;
        }
        return true;
    };
    const unsigned first = word(h + 3);
    std::vector<Color> palette(indexed ? word(h + 5) : 0);
    for (auto& color : palette)
        if (!readColor(color))
            return false;
    auto readPixel = [&](Color& c) {
        if (!indexed)
            return readColor(c);
        Byte index[2] = {};
        if (!read(index, h[16] / 8) || word(index) < first || word(index) - first >= palette.size())
            return false;
        c = palette[word(index) - first];
        return true;
    };

    if (!image.InitTrash(alpha ? Image_Format_BGRA : Image_Format_BGR, width, height))
        return false;
    auto fail = [&]() { image.Clear(); return false; };
    const unsigned stride = alpha ? 4 : 3;
    size_t pos = 0;
    while (pos < pixels) {
        Byte packet = 0;
        if (rle && !read(&packet, 1))
            return fail();
        const unsigned count = (packet & 127) + 1;
        if (count > pixels - pos)
            return fail();
        Color c = {};
        for (unsigned i = 0; i < count; ++i, ++pos) {
            if ((i == 0 || !(packet & 128)) && !readPixel(c))
                return fail();
            const size_t x = (h[17] & 16) ? width - 1 - pos % width : pos % width;
            const size_t y = (h[17] & 32) ? pos / width : height - 1 - pos / width;
            std::memcpy(image.ChangeRow(y) + x * stride, c.data(), stride);
        }
    }
    return true;
}
