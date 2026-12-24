#include <Poly_Triangulation.hxx>
#include <TopLoc_Location.hxx>
#include <Precision.hxx>
#include <gp_Vec.hxx>
#include <algorithm>
#include <array>
#include <chrono>
#include <iostream>
#include <map>
#include <numeric>
#include <unordered_map>
#include <vector>
#include <random>
#include "../../src/measure/sampled_distance.h"
#include <windows.h>
#include <psapi.h>

struct MeshUtils {
    static void setNode(const Handle(Poly_Triangulation)& m, int i, const gp_Pnt& p) { m->SetNode(i,p); }
    static void setTriangle(const Handle(Poly_Triangulation)& m, int i, const Poly_Triangle& t) { m->SetTriangle(i,t); }
};
struct Features {
#include "features.inc"
};

static double reference(const std::vector<gp_Pnt>& a, const std::vector<gp_Pnt>& b)
{
    if (a.empty() || b.empty()) return -1.;
    double best = 0.;
    for (size_t i = 0; i < a.size(); i += (a.size()+2047)/2048)
        for (size_t j = 0; j < b.size(); j += (b.size()+2047)/2048)
            best = std::max(best, a[i].SquareDistance(b[j]));
    return std::sqrt(best);
}

static int checkDistance()
{
    std::mt19937 gen(123);
    std::uniform_real_distribution<double> random(-100.,100.);
    for (int kind : {0,1}) {
        std::vector<gp_Pnt> a, b;
        for (int n : {0,1,15,16,31,32,63,64,65,721,2048,2049,8195}) {
            a.clear(); b.clear();
            for (int i = 0; i < n; ++i) {
                a.emplace_back(random(gen),random(gen),random(gen));
                b.emplace_back(random(gen),random(gen),random(gen));
            }
            if (!kind) {
                auto byX = [](gp_Pnt p, gp_Pnt q) { return p.X() < q.X(); };
                std::sort(a.begin(), a.end(), byX);
                std::sort(b.begin(), b.end(), byX);
            }
            if (reference(a,b) != Vexo::sampledPointMaxDistance(a,b)) return 2;
            if (n != 2048) continue;
            for (auto fn : {&reference, &Vexo::sampledPointMaxDistance}) {
                std::vector<double> ms;
                for (int i=0; i<11; ++i) {
                    const auto start = std::chrono::steady_clock::now();
                    volatile double value = fn(a,b);
                    ms.push_back(std::chrono::duration<double,std::milli>(
                        std::chrono::steady_clock::now()-start).count());
                }
                std::sort(ms.begin(),ms.end());
                std::cout << "distance kind=" << kind << " reference=" << (fn == &reference)
                          << " medianMs=" << ms[5] << std::endl;
            }
        }
    }
    return 0;
}

int main(int argc, char** argv)
{
    if (argc == 1) return checkDistance();
    if (argc != 3) return 1;
    const int n = std::stoi(argv[1]), kind = std::stoi(argv[2]);
    if (n < 2 || n > 2000) return 1;
    const int w = n+1;
    Handle(Poly_Triangulation) mesh = new Poly_Triangulation(w*w, 2*n*n, false);
    int t = 0;
    for (int y = 0; y <= n; ++y) {
        for (int x = 0; x <= n; ++x) {
            const int i = y*w+x+1;
            const double z = kind == 1 ? (x%2) : 0;
            const int px = kind == 3 && x == n ? n-2 : (kind == 2 && x == n ? n-1 : x);
            mesh->SetNode(i, gp_Pnt(px, y, z));
            if (x < n && y < n) {
                mesh->SetTriangle(++t, Poly_Triangle(i,i+1,i+w));
                mesh->SetTriangle(++t, Poly_Triangle(i+1,i+w+1,i+w));
            }
        }
    }
    std::cout << "kind=" << kind << " triangles=" << t << " ms=";
    for (int run = 0; run < 5; ++run) {
        Features f;
        f.source = mesh;
        const auto start = std::chrono::steady_clock::now();
        f.buildFeatures();
        std::cout << std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count() << " ";
        if (run) continue;
        PROCESS_MEMORY_COUNTERS mem{};
        GetProcessMemoryInfo(GetCurrentProcess(), &mem, sizeof(mem));
        size_t h = 0;
        auto add = [&](size_t v) { h = h*1000003 + v; };
        auto point = [&](gp_Pnt p) { add(p.X()); add(p.Y()); add(p.Z()); };
        for (auto p : f.corners) point(p);
        for (auto l : f.lines) { point(l.first); point(l.second); }
        for (auto m : f.patches) {
            add(m->NbNodes()); add(m->NbTriangles());
            for (int i=1; i<=m->NbNodes(); ++i) point(m->Node(i));
            for (int i=1; i<=m->NbTriangles(); ++i) {
                int a,b,c;
                m->Triangle(i).Get(a,b,c);
                add(a); add(b); add(c);
            }
        }
        std::cout << "peakKiB=" << mem.PeakWorkingSetSize/1024 << " hash=" << h << " ";
    }
    std::cout << std::endl;
}
