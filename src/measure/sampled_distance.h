#pragma once

#include <gp_Pnt.hxx>
#include <algorithm>
#include <cmath>
#include <vector>

namespace Vexo {

// Preserve the original stride and sample order. Bound consecutive blocks of
// samples by their farthest box corner before evaluating individual distances.
inline double sampledPointMaxDistance(const std::vector<gp_Pnt>& a, const std::vector<gp_Pnt>& b)
{
    if (a.empty() || b.empty())
        return -1.;
    const size_t da = (a.size() + 2047) / 2048;
    const size_t db = (b.size() + 2047) / 2048;
    double best = 0.;
    if (a.size() < 16 || b.size() < 64) {
        for (size_t i = 0; i < a.size(); i += da)
            for (size_t j = 0; j < b.size(); j += db)
                best = std::max(best, a[i].SquareDistance(b[j]));
        return std::sqrt(best);
    }

    struct Block { gp_Pnt low, high; };
    constexpr size_t blockSize = 32;
    const size_t step = db * blockSize;
    std::vector<Block> blocks;
    blocks.reserve((b.size() + step - 1) / step);
    for (size_t start = 0; start < b.size(); start += step) {
        Block box{b[start], b[start]};
        for (size_t j = start + db; j < std::min(start + step, b.size()); j += db) {
            for (int axis = 1; axis <= 3; ++axis) {
                box.low.SetCoord(axis, std::min(box.low.Coord(axis), b[j].Coord(axis)));
                box.high.SetCoord(axis, std::max(box.high.Coord(axis), b[j].Coord(axis)));
            }
        }
        blocks.push_back(box);
    }
    auto farCoord = [](double x, double lo, double hi) {
        return std::abs(x - lo) > std::abs(x - hi) ? lo : hi;
    };
    for (size_t i = 0; i < a.size(); i += da) {
        const auto& p = a[i];
        for (size_t k = 0; k < blocks.size(); ++k) {
            const auto& box = blocks[k];
            const gp_Pnt corner(farCoord(p.X(), box.low.X(), box.high.X()),
                                farCoord(p.Y(), box.low.Y(), box.high.Y()),
                                farCoord(p.Z(), box.low.Z(), box.high.Z()));
            if (p.SquareDistance(corner) <= best)
                continue;
            const size_t end = std::min((k + 1) * step, b.size());
            for (size_t j = k * step; j < end; j += db)
                best = std::max(best, p.SquareDistance(b[j]));
        }
    }
    return std::sqrt(best);
}

} // namespace Vexo
