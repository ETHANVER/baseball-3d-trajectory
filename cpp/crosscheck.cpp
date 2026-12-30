// 四個版本互相核對：讀入輸入檔，逐組計算並輸出。用法：crosscheck.exe <輸入.txt> <輸出.txt>
#include <cstdio>
#include <fstream>
#include <sstream>
#include "scene.h"

int wmain(int argc, wchar_t** argv) {
    if (argc < 3) return 1;
    std::ifstream f(argv[1]); std::ofstream g(argv[2], std::ios::binary); std::string line;
    while (std::getline(f, line)) {
        std::istringstream s(line); std::vector<double> v; for (double x; s >> x;) v.push_back(x);
        if (v.size() < 31) continue;
        Input q; q.kmh = v[0]; q.cd = v[1]; q.cs = v[2]; q.cl = v[3]; q.x0 = { v[4], v[5], v[6] }; q.target = { v[7], v[8] };
        for (int k = 0; k < 2; k++) { double* c = &v[9 + 7 * k]; q.cam[k] = Camera({ c[0], c[1], c[2] }, c[3], c[4], c[5], c[6]); }
        q.fps = v[23]; q.px = v[24]; q.dt = v[25]; q.miss = v[26]; q.seed = (long long)v[27]; q.sync = v[28] != 0; q.height = v[29]; q.yp = v[30];
        try {
            Case r = runCase(q); const Fit& a = r.fit; Vec o(a.a);
            for (double x : { a.dt, r.p.t, r.p.X[0], r.p.X[2], r.p.v[0], r.p.v[1], r.p.v[2], a.rms, a.sigma, a.cond(), (double)a.it, r.sx, r.sz, r.v.m, r.v.s, (double)r.v.call,
                             r.lin[0], r.lin[2], r.tri[0], r.tri[2], r.trueX[0], r.trueX[2], a.m / 2.0, r.sdt }) o.push_back(x);
            for (size_t i = 0; i < o.size(); i++) { char b[40]; if (std::isnan(o[i])) strcpy(b, "nan"); else sprintf(b, "%.17g", o[i]); g << (i ? " " : "") << b; }
            g << "\n";
        } catch (Err& e) { g << "錯誤 " << e.what() << "\n"; }
    }
}
