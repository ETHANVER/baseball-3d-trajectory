# 讀 MLB Statcast 公開投球數值（baseballsavant.mlb.com），換算成本專題的座標與係數
# 只保留數值樣本與統計，不保留球員或球隊資料
import csv
import io
import json
import os
import sys
import urllib.request
import numpy as np
from pitch import G, aero_k

FT = 0.3048
DAYS = ("2024-08-15", "2024-09-01", "2024-09-15")
TYPES = {"FF": "四縫線直球", "SI": "伸卡球", "SL": "滑球", "ST": "橫掃球", "CU": "曲球", "CH": "變速球"}
URL = ("https://baseballsavant.mlb.com/statcast_search/csv?all=true&hfGT=R%7C&player_type=pitcher"
       "&game_date_gt={0}&game_date_lt={0}&min_pitches=0&min_results=0&group_by=name&sort_col=pitches&sort_order=desc&min_pas=0&type=details")
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..", "資料", "投球樣本.json")


def convert(row, K):
    # Statcast 給 y=50 ft 的速度與固定加速度；退回出手點，並由加速度換算三個係數
    f = lambda k: float(row[k]) * FT
    v50, a = np.array([f("vx0"), f("vy0"), f("vz0")]), np.array([f("ax"), f("ay"), f("az")])
    rel = np.array([f("release_pos_x"), f("release_pos_y"), f("release_pos_z")])
    # 50 ft 到出手點：y(t) = 50 ft + vy t + ay t^2/2 = 出手點 y，取接近 0 的負根
    d = rel[1] - 50 * FT
    t = (-v50[1] - np.sqrt(v50[1]**2 + 2 * a[1] * d)) / a[1]
    v0 = v50 + a * t
    yp = 17 / 12 * FT                                             # Statcast 的進壘點在本壘板前緣
    tf = (-v0[1] - np.sqrt(v0[1]**2 - 2 * a[1] * (rel[1] - yp))) / a[1]
    vm = v0 + a * tf / 2                                          # 飛行中間的速度
    s, aa = np.linalg.norm(vm), a + [0, 0, G]
    u = vm / s
    side = np.array([-u[1], u[0], 0]) / np.hypot(u[0], u[1])
    up = np.cross(u, side)
    c = np.array([-aa @ u, aa @ side, aa @ up]) / (K * s * s)
    return [*rel, *v0, *c, f("plate_x"), f("plate_z"), f("sz_top"), f("sz_bot"), float(row["release_spin_rate"] or "nan"), tf]


def main():
    K, rows, total = aero_k(), [], 0
    for d in DAYS:
        q = urllib.request.Request(URL.format(d), headers={"User-Agent": "Mozilla/5.0 (coursework)"})
        text = urllib.request.urlopen(q, timeout=80).read().decode("utf-8-sig")
        part = list(csv.DictReader(io.StringIO(text)))
        total += len(part)
        for r in part:
            if r["pitch_type"] in TYPES:
                try:
                    z = convert(r, K)
                except (ValueError, KeyError):
                    continue
                if np.all(np.isfinite(z)):
                    rows.append((r["pitch_type"], z))
        print(d, "讀到", len(part), "球，可用累計", len(rows))
    names = ["x0", "y0", "z0", "vx0", "vy0", "vz0", "CD", "CS", "CL", "plate_x", "plate_z", "sz_top", "sz_bot", "rpm", "tf"]
    A, code = np.array([z for _, z in rows]), np.array([t for t, _ in rows])
    stat = {}
    for t, n in TYPES.items():
        q = A[code == t]
        right = q[q[:, 0] < 0]                                    # 捕手視角左側出手，多為右投
        stat[t] = dict(name=n, n=len(q), n_right=len(right), mean=dict(zip(names, right.mean(0).tolist())), std=dict(zip(names, right.std(0, ddof=1).tolist())),
                       kmh=float(3.6 * np.linalg.norm(right[:, 3:6], axis=1).mean()))
        print(n, len(q), len(right), {k: round(v, 3) for k, v in stat[t]["mean"].items()}, round(stat[t]["kmh"], 1))
    pick = np.random.default_rng(2026).choice(len(A), 2000, replace=False)
    json.dump(dict(source="MLB Statcast Search, baseballsavant.mlb.com", days=DAYS, total=total, usable=len(A), K=K, columns=names, stat=stat,
                   pct={n: np.percentile(A[:, i], [0.5, 50, 99.5]).tolist() for i, n in enumerate(names)},
                   type=code[pick].tolist(), sample=np.round(A[pick], 5).tolist()), open(OUT, "w", encoding="utf-8"), ensure_ascii=False)
    print({n: np.percentile(A[:, i], [0.5, 50, 99.5]).round(3).tolist() for i, n in enumerate(names)})


if __name__ == "__main__":
    main()
