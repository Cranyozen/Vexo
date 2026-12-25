// Compare the generated functions with the unmodified OCCT implementations.
#include <cstdio>
#include <cstring>
#include <sys/types.h>
#include <AppCont_ContMatrices.hxx>
#include <Resource_ConvertUnicode.hxx>

#define VBernstein OriginalVBernstein
#include <AppCont/AppCont_ContMatrices_4.cxx>
#undef VBernstein

namespace original {
#include <Resource/Resource_ConvertUnicode.c>
}

int main()
{
    for (int order = 2; order <= 26; ++order) {
        for (int count = 1; count <= 24; ++count) {
            math_Matrix a(1, order, 1, count), b(1, order, 1, count);
            OriginalVBernstein(order, count, a);
            VBernstein(order, count, b);
            for (int i = 1; i <= order; ++i) {
                for (int j = 1; j <= count; ++j) {
                    if (std::memcmp(&a(i,j), &b(i,j), sizeof(double))) {
                        std::fprintf(stderr, "Matrix %dx%d differs at %d,%d\n", order, count, i, j);
                        return 1;
                    }
                }
            }
        }
    }
    using Convert = void (*)(unsigned*, unsigned*);
    const Convert before[] = {original::Resource_unicode_to_gb, original::Resource_gb_to_unicode,
        original::Resource_sjis_to_unicode, original::Resource_unicode_to_sjis,
        original::Resource_euc_to_unicode, original::Resource_unicode_to_euc};
    const Convert after[] = {Resource_unicode_to_gb, Resource_gb_to_unicode,
        Resource_sjis_to_unicode, Resource_unicode_to_sjis,
        Resource_euc_to_unicode, Resource_unicode_to_euc};
    for (int fn = 0; fn < 6; ++fn) {
        for (unsigned code = 0; code < 65536; ++code) {
            unsigned hi = code >> 8, lo = code & 255, x = hi, y = lo;
            before[fn](&hi, &lo);
            after[fn](&x, &y);
            if (hi != x || lo != y) {
                std::fprintf(stderr, "Conversion %d differs at %04x\n", fn, code);
                return 1;
            }
        }
    }
    std::puts("105000 coefficients and 393216 conversions match");
}
