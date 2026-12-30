# 兩部攝影機的架設誤差同時存在時，進壘點會差多少（報告 5.9 節）。執行：python errorbudget.py
# 表 8 一次只改一項；這裡讓兩部攝影機的位置（三個方向）、水平角與俯角同時偏離，影像不加雜訊。
import csv
import json
import os
import numpy as np
from scene import *

POS, ANG = 0.01, 0.1        # 誤差範圍：位置 ±1 cm（以 m 表示）、角度 ±0.1 度
ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")


def shifted(cam, d):
    # d 是 5 個 -1 到 1 的亂數：x、y、z、水平角、俯角各自佔誤差範圍的比例
    return Camera(cam.C + POS * d[:3], cam.yaw + ANG * d[3], cam.pitch + ANG * d[4], *cam.f)


def main():
    K, cams = aero_k(), [thesis_cam(1), thesis_cam(2)]
    with open(os.path.join(ROOT, "資料", "投球樣本.csv"), encoding="utf-8-sig") as f:
        rows = list(csv.DictReader(f))
    rng = np.random.default_rng(2026)                   # 固定種子，重跑得到相同結果
    dist, fail = [], 0
    for r in rows:
        v0 = [float(r[k]) for k in ("vx0", "vy0", "vz0")]
        x0 = [float(r[k]) for k in ("x0", "y0", "z0")]
        c = [float(r[k]) for k in ("CD", "CS", "CL")]
        X, V = truth(v0, x0, c, K)
        true = cross_plate(X, V, 4e-3, Y_MID)[1]
        obs = observe(X, V, 4e-3, cams, 120)            # 影像由正確的攝影機拍出
        wrong = [(shifted(cam, rng.uniform(-1, 1, 5)), t, uv) for cam, t, uv in obs]   # 求解時用有誤差的設定
        try:
            p = plate(fit(wrong, K), Y_MID)[1]
            dist.append(100 * np.hypot(p[0] - true[0], p[2] - true[2]))     # 換成 cm
        except ValueError:
            fail += 1
    d = np.array(dist)
    out = dict(球數=len(d), 無法求解=fail, 位置誤差範圍_cm=100 * POS, 角度誤差範圍_度=ANG,
               平均_cm=float(d.mean()), 中位數_cm=float(np.median(d)), 第95百分位_cm=float(np.percentile(d, 95)),
               最大_cm=float(d.max()), 超過1cm的比例=float((d > 1).mean()))
    with open(os.path.join(ROOT, "結果", "架設誤差.json"), "w", encoding="utf-8") as f:
        json.dump(out, f, ensure_ascii=False, indent=1)
    print(json.dumps(out, ensure_ascii=False, indent=1))


if __name__ == "__main__":
    main()
