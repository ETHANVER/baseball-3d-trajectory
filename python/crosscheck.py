# 四個版本互相核對：同一組輸入，各版本自己模擬影像、求解並判定，再比較 33 個輸出
# 用法：python crosscheck.py 產生 / python crosscheck.py 比較 <名稱>
import json
import os
import sys
import numpy as np
from scene import *

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "結果", "核對")
NAMES = "x0 y0 z0 vx vy vz C_D C_S C_L 時間差 通過時間 進壘x 進壘z 通過vx 通過vy 通過vz 殘差均方根 標準誤差 條件數 迭代 標準差x 標準差z 壓線量 壓線標準差 判定 等加速度x 等加速度z 三角定位x 三角定位z 真值x 真值z 影像點數 時間差標準差".split()


def cases():
    g, out = np.random.default_rng(2026), []
    names = list(PITCHES)
    for i in range(60):
        p = defaults()
        n = names[i % 6]
        p.update(zip(("kmh", "cd", "cs", "cl"), PITCHES[n]))
        p["kmh"] += g.uniform(-15, 10)
        p["tx"], p["tz"] = g.uniform(-.45, .45), g.uniform(.35, 1.15)
        p["x0"], p["z0"] = g.uniform(-1.1, 1.1), g.uniform(1.2, 2.1)
        a, b = [(1, 2), (1, 3), (1, 4), (2, 3), (2, 4), (3, 4)][i // 6 % 6]
        set_cam(p, 1, thesis_cam(a))
        set_cam(p, 2, thesis_cam(b))
        if i % 5 == 4:                                      # 自訂位置，對準球路中點
            C = [g.uniform(-25, 25), g.uniform(-25, -8), g.uniform(2, 10)]
            set_cam(p, 2, Camera(C, *aim(C, MID_AIR), g.uniform(900, 3000), g.uniform(900, 3000)))
        p["fps"], p["px"] = float(g.choice([30, 60, 120, 240, 480])), float(g.choice([0, .5, 1, 2, 5]))
        p["miss"], p["seed"] = float(g.choice([0, 0, 10, 40])), int(g.integers(1, 10**6))
        p["sync"] = int(i % 3 == 2)
        p["dt"] = g.uniform(-15, 15) if p["sync"] else 0.0
        p["height"], p["yp"] = g.uniform(1.5, 2.05), [Y_MID, Y_PLATE][i % 2]
        out.append(p)
    bad = [dict(c2x=8 * FT, c2y=-10 * FT, c2z=10 * FT, yaw2=-20.0), dict(yaw1=180.0, yaw2=180.0), dict(kmh=30.0), dict(fps=5.0), dict(miss=100.0),
           dict(c1y=60.0, c2y=61.0, yaw1=0.0, yaw2=0.0)]    # 兩機同位置、都看不到球、球落地、張數太少、全部遺失、背對
    return out + [{**defaults(), **b} for b in bad]


def run(p):
    try:
        return " ".join(repr(float(v)) for v in case_vector(run_case(p)))
    except ValueError as e:
        return "錯誤 " + str(e)


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    if sys.argv[1] == "產生":
        c = cases()
        open(os.path.join(OUT, "輸入.txt"), "w", encoding="utf-8", newline="\n").writelines(" ".join(repr(float(p[k])) for k in FIELDS) + "\n" for p in c)
        r = [run(p) for p in c]
        open(os.path.join(OUT, "Python.txt"), "w", encoding="utf-8", newline="\n").write("\n".join(r) + "\n")
        print(sum(not q.startswith("錯誤") for q in r), "組有解")
        print("\n".join(q for q in r if q.startswith("錯誤")))
    else:
        rd = lambda n: open(os.path.join(OUT, n + ".txt"), encoding="utf-8").read().split("\n")[:-1]
        A, B = rd("Python"), rd(sys.argv[2])
        assert len(A) == len(B), (len(A), len(B))
        worst, err, diff = np.zeros(len(NAMES)), [], 0
        for i, (a, b) in enumerate(zip(A, B)):
            if a.startswith("錯誤") or b.startswith("錯誤"):
                err.append(a == b)
                if a != b:
                    print("第", i + 1, "組不同：", a[:60], "|", b[:60])
                continue
            x, y = np.array(a.split(), float), np.array(b.split(), float)
            d = abs(x - y) / np.maximum(1, abs(x))
            d[np.isnan(x) & np.isnan(y)] = 0                # 對照方法兩邊都解不出來
            worst = np.maximum(worst, d)
            diff += x[19] != y[19] or x[24] != y[24]
        res = dict(name=sys.argv[2], cases=len(A), solved=len(A) - len(err), errors=len(err), same_error=all(err), max=float(worst.max()),
                   where=NAMES[int(worst.argmax())], it_or_call_differs=int(diff), plate_cm=float(100 * worst[[11, 12]].max()), per=dict(zip(NAMES, worst.tolist())))
        json.dump(res, open(os.path.join(OUT, sys.argv[2] + "_比較.json"), "w", encoding="utf-8"), ensure_ascii=False, indent=1)
        print({k: v for k, v in res.items() if k != "per"})
