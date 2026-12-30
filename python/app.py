# 以兩部攝影機重建棒球三維軌跡與進壘點：互動介面。執行：python app.py
import ctypes
import math
import queue
import sys
import threading
import time
import tkinter as tk
from tkinter import ttk
import numpy as np
import matplotlib
from matplotlib.backends.backend_tkagg import FigureCanvasTkAgg
from matplotlib.figure import Figure
from matplotlib.patches import Circle, Polygon, Rectangle
from scene import *

# 顏色各有固定意義
BG, PANEL, INPUT, LINE = "#121715", "#1B2320", "#28332E", "#46544D"
TEXT, SUB = "#EEF2EC", "#A6B3AC"
BALL, CAM = "#FF6A55", ("#29A6FF", "#70E7FF")       # 求得的球路與球；攝影機一、二
YES, NO = "#F5C83B", "#7BDCA6"                      # 好球、壞球
MARK, NTH = ("o", "s"), "一二"
WIN = sys.platform == "win32"
ZH, NUM = ("Microsoft JhengHei UI", "Bahnschrift") if WIN else ("Noto Sans CJK TC", "Noto Sans CJK TC")
FPS = (30, 60, 120, 240, 480)
OWN, CAMS = "自訂", [f"論文攝影機 {k}" for k in (1, 2, 3, 4)]
matplotlib.rcParams.update({
    "font.family": ["Bahnschrift", "Microsoft JhengHei", "Noto Sans CJK JP", "DejaVu Sans"], "font.size": 9, "axes.unicode_minus": False,
    "figure.facecolor": BG, "axes.facecolor": BG, "axes.edgecolor": LINE, "axes.spines.top": False, "axes.spines.right": False,
    "text.color": TEXT, "axes.labelcolor": SUB, "xtick.color": SUB, "ytick.color": SUB, "axes.titlesize": 10.5, "axes.titlecolor": TEXT,
    "axes.titlelocation": "left", "legend.fontsize": 8.5, "legend.facecolor": PANEL, "legend.edgecolor": LINE, "legend.fancybox": False})

# 名稱、[欄位, 下限, 上限]、小數位
CAM_ROWS = [("位置 x、y、z m", [("c%dx", -130, 130), ("c%dy", -40, 130), ("c%dz", .3, 40)], 2),
            ("水平角、俯角", [("yaw%d", -360, 360), ("pitch%d", -89, 89)], 2), ("焦距 fx、fy", [("fx%d", 300, 20000), ("fy%d", 300, 20000)], 0)]
HELP = [("座標", "原點在本壘板尖端，x 向右（捕手視角）、y 指向投手、z 向上，單位 m。"),
        ("未知數", "出手位置、出手速度，以及阻力、側向、升力三個係數，共 9 個；兩機不同步時多 1 個時間差。"),
        ("求解", "影像座標對球路取泰勒一階後，每個像素座標是一條線性方程式。空氣力由前一次的速度以梯形法積分兩次，用正規方程與 Cholesky 分解求最小平方解，重複到係數不變。"),
        ("進壘點", "用割線法求球通過量測平面的時間。標準差由影像殘差與正規方程的反矩陣算出，不需事先知道雜訊大小。"),
        ("判定", "壓線量 = 球半徑 - 球心到好球帶的距離。大於 2 倍標準差判好球，小於負 2 倍判壞球，其餘為無法分辨。2 倍是本專題自訂的門檻。"),
        ("好球帶", "寬 17 吋，上緣為身高的 53.5%，下緣為 27%，在本壘板中間量測，依大聯盟 2026 年電子好球帶。"),
        ("模擬影像", "影像由四階 Runge-Kutta 產生的球路投影，再加常態雜訊。這一步只提供已知真值的測試資料，不是求解方法。"),
        ("資料來源", "攝影機 1 至 4 的位置、角度與焦距取自陳佳柔（2026）國立清華大學碩士論文；球種數值為 MLB Statcast 三天公開數值的右投平均。論文只用一部攝影機，本程式用兩部。")]


class App:
    def __init__(self, root):
        self.root, self.scale = root, root.winfo_fpixels("1i") / 96 if WIN else 1.0
        root.title("以兩部攝影機重建棒球三維軌跡與進壘點（Python 版）")
        sw, sh = root.winfo_screenwidth(), root.winfo_screenheight()
        w, h = min(self.px(1440), sw - 30), min(self.px(860), sh - self.px(80))
        root.geometry(f"{w}x{h}+{(sw - w) // 2}+{max((sh - h) // 2 - self.px(30), 0)}")
        root.minsize(min(self.px(1180), w), min(self.px(700), h))
        root.configure(bg=BG)
        if not WIN:                                 # 雲端桌面的大小會跟著瀏覽器改，啟動後直接最大化
            root.after(1500, lambda: root.attributes("-zoomed", True))
        root.protocol("WM_DELETE_WINDOW", self.close)
        self.entry, self.r, self.p, self.saved, self.page = {}, None, defaults(), [None, None], 0
        self.playing, self.stop, self.jobs, self.fresh, self.busy = None, threading.Event(), queue.Queue(), set(), False
        self.dark()
        root.columnconfigure(1, weight=1)
        root.rowconfigure(0, weight=1)
        self.build_left()
        self.build_middle()
        self.build_right()
        self.build_foot()
        self.show(0)
        self.on_reset()
        root.after(60, self.poll)

    # ---------------------------------------------------------------- 外觀
    def px(self, n):
        return round(n * self.scale)

    def font(self, size, name=ZH, *style):
        return (name, -self.px(size), *style)

    def dark(self):
        try:                                        # 標題列改成深色，舊版 Windows 不支援就略過
            self.root.update_idletasks()
            hwnd = ctypes.windll.user32.GetParent(self.root.winfo_id())
            for a, v in ((20, 1), (35, 0x151712)):
                ctypes.windll.dwmapi.DwmSetWindowAttribute(hwnd, a, ctypes.byref(ctypes.c_int(v)), 4)
        except (AttributeError, OSError):
            pass
        st = ttk.Style(self.root)
        st.theme_use("clam")
        st.configure("TCombobox", fieldbackground=INPUT, background=INPUT, foreground=TEXT, bordercolor=LINE, lightcolor=INPUT, darkcolor=INPUT, arrowcolor=SUB, padding=self.px(1))
        st.map("TCombobox", fieldbackground=[("readonly", INPUT)], foreground=[("readonly", TEXT)], selectbackground=[("readonly", INPUT)],
               selectforeground=[("readonly", TEXT)], bordercolor=[("focus", TEXT)], background=[("active", LINE)])
        for k, v in dict(background=INPUT, foreground=TEXT, selectBackground=LINE, selectForeground=TEXT, borderWidth=0, font=self.font(12)).items():
            self.root.option_add(f"*TCombobox*Listbox.{k}", v)
        st.configure("Horizontal.TScale", background=BG, troughcolor=INPUT, bordercolor=BG, lightcolor=SUB, darkcolor=SUB)

    def label(self, parent, text="", size=12, fg=SUB, bg=None, name=ZH, **kw):
        return tk.Label(parent, text=text, font=self.font(size, name), fg=fg, bg=bg or parent["bg"], bd=0, **kw)

    def button(self, parent, text, cmd, bg=INPUT, fg=TEXT):
        return tk.Button(parent, text=text, command=cmd, font=self.font(13), bg=bg, fg=fg, activebackground=LINE, activeforeground=TEXT, relief="flat", bd=0,
                         highlightthickness=self.px(1), highlightbackground=LINE, highlightcolor=TEXT, padx=self.px(8), pady=self.px(2), cursor="hand2")

    def combo(self, parent, items, cmd, width=12):
        q = ttk.Combobox(parent, values=items, state="readonly", font=self.font(12), width=width)
        q.set(items[0])
        q.bind("<<ComboboxSelected>>", lambda e: (q.selection_clear(), cmd()))
        return q

    def canvas(self, parent, **grid):
        fig = Figure(dpi=96 * self.scale)
        c = FigureCanvasTkAgg(fig, parent)
        c.get_tk_widget().configure(bg=BG, highlightthickness=0, width=self.px(100), height=self.px(100))
        c.get_tk_widget().grid(sticky="nsew", **grid)
        return fig, c

    # ---------------------------------------------------------------- 左側參數
    def build_left(self):
        f = self.left = tk.Frame(self.root, bg=PANEL, padx=self.px(16), pady=self.px(8), width=self.px(304))
        f.grid(row=0, column=0, rowspan=2, sticky="ns")
        f.columnconfigure(1, weight=1, minsize=self.px(178))
        self.row = 0
        self.head("投球")
        self.kind = self.pick("球種", [*PITCHES, OWN], self.on_kind)
        self.nums("球速 km/h", [("kmh", 80, 170)], 1, self.on_coef)
        self.nums("係數 D、S、L", [("cd", .1, .6), ("cs", -.4, .4), ("cl", -.4, .4)], 2, self.on_coef)
        self.nums("出手 x、y、z m", [("x0", -1.5, 1.5), ("y0", 15.5, 17.5), ("z0", .3, 2.3)], 2)
        self.nums("目標 x、z cm", [("tx", -100, 100), ("tz", 0, 180)], 1)
        self.cam = []
        for k in (1, 2):
            self.head("攝影機" + NTH[k - 1], CAM[k - 1])
            g = tk.Frame(f, bg=PANEL)
            g.grid(row=self.row, column=0, columnspan=2, sticky="ew", pady=self.px(1))
            g.columnconfigure(0, weight=1)
            q = self.combo(g, CAMS + [OWN], lambda k=k: self.on_cam_pick(k))
            q.grid(row=0, column=0, sticky="ew", padx=(0, self.px(6)))
            b = self.button(g, "對準球路", lambda k=k: self.on_aim(k))
            b.configure(font=self.font(12), pady=0)
            b.grid(row=0, column=1)
            self.cam.append(q)
            self.row += 1
            for name, cols, d in CAM_ROWS:
                self.nums(name, [(c % k, lo, hi) for c, lo, hi in cols], d, lambda k=k: self.on_cam(k))
        self.head("影像條件")
        self.fps = self.pick("每秒張數", [str(v) for v in FPS], self.calc)
        self.nums("影像雜訊 像素", [("px", 0, 5)], 2)
        self.nums("兩機時間差 ms", [("dt", -30, 30)], 2)
        self.sync = tk.IntVar()
        tk.Checkbutton(f, text="一起求時間差", variable=self.sync, command=self.calc, font=self.font(12), fg=TEXT, bg=PANEL, activebackground=PANEL, activeforeground=TEXT,
                       selectcolor=INPUT, bd=0, highlightthickness=0).grid(row=self.row, column=1, sticky="w")
        self.row += 1
        self.nums("遺失影像 %", [("miss", 0, 70)], 0)
        self.nums("亂數種子", [("seed", 1, 999999)], 0)
        self.head("判定")
        self.nums("打者身高 cm", [("height", 140, 210)], 0)
        self.plane = self.pick("量測平面", ["本壘板中間", "本壘板前緣"], self.calc)
        g = tk.Frame(f, bg=PANEL)
        g.grid(row=self.row, column=0, columnspan=2, sticky="ew", pady=(self.px(8), self.px(4)))
        g.columnconfigure(0, weight=1)
        b = self.button(g, "計算", self.calc, BALL, BG)
        b.configure(font=self.font(13, ZH, "bold"))
        b.grid(row=0, column=0, sticky="ew")
        self.button(g, "換雜訊", self.on_seed).grid(row=0, column=1, padx=self.px(6))
        self.button(g, "重設", self.on_reset).grid(row=0, column=2)
        self.msg = self.label(f, size=12, fg=YES, wraplength=self.px(270), justify="left", anchor="nw")
        self.msg.grid(row=self.row + 1, column=0, columnspan=2, sticky="nw")

    def head(self, text, fg=TEXT):
        q = self.label(self.left, text, 14, fg)
        q.configure(font=self.font(14, ZH, "bold"))
        q.grid(row=self.row, column=0, columnspan=2, sticky="w", pady=(self.px(5), 0))
        self.row += 1

    def pick(self, text, items, cmd):
        self.label(self.left, text).grid(row=self.row, column=0, sticky="w")
        q = self.combo(self.left, items, cmd)
        q.grid(row=self.row, column=1, sticky="ew", pady=self.px(1))
        self.row += 1
        return q

    def nums(self, text, cols, d, cmd=None):
        self.label(self.left, text).grid(row=self.row, column=0, sticky="w", padx=(0, self.px(8)))
        g = tk.Frame(self.left, bg=PANEL)
        g.grid(row=self.row, column=1, sticky="ew", pady=self.px(1))
        for i, (key, lo, hi) in enumerate(cols):
            g.columnconfigure(i, weight=1, uniform="n")
            e = tk.Entry(g, width=5, font=self.font(12, NUM), bg=INPUT, fg=TEXT, insertbackground=TEXT, justify="right", relief="flat",
                         highlightthickness=self.px(1), highlightbackground=LINE, highlightcolor=TEXT)
            e.grid(row=0, column=i, sticky="ew", padx=(self.px(4) if i else 0, 0))
            go = lambda ev, c=cmd: (c or self.calc)()
            e.bind("<Return>", go)
            e.bind("<FocusOut>", lambda ev, k=key, c=cmd: self.changed(k) and (c or self.calc)())
            self.entry[key] = (e, lo, hi, d, text)
        self.row += 1

    # ---------------------------------------------------------------- 輸入
    def write(self, key, v):
        e, _, _, d, _ = self.entry[key]
        e.delete(0, "end")
        e.insert(0, f"{v * (100 if key in ('tx', 'tz', 'height') else 1):.{d}f}")
        e.shown, e.exact = e.get(), v               # 顯示取小數位，計算用原值

    def value(self, key):
        e, lo, hi, d, text = self.entry[key]
        if e.get() == getattr(e, "shown", None):
            v = e.exact
        else:
            unit = 100 if key in ("tx", "tz", "height") else 1
            try:
                v = float(e.get())
            except ValueError:
                v = math.nan
            if not lo <= v <= hi:
                e.configure(highlightbackground=BALL, highlightcolor=BALL)
                raise ValueError(f"「{text}」要填 {lo:g} 到 {hi:g} 的數字")
            v /= unit
        e.configure(highlightbackground=LINE, highlightcolor=TEXT)
        return v

    def changed(self, key):
        e = self.entry[key][0]
        return e.get() != getattr(e, "used", e.shown)

    def fill(self, p):
        for k in self.entry:
            self.write(k, p[k])

    def on_kind(self):
        if self.kind.get() in PITCHES:
            for k, v in zip(("kmh", "cd", "cs", "cl"), PITCHES[self.kind.get()]):
                self.write(k, v)
        self.calc()

    def on_coef(self):
        try:
            v = [self.value(k) for k in ("kmh", "cd", "cs", "cl")]
            self.kind.set(next((n for n, q in PITCHES.items() if max(abs(a - b) for a, b in zip(q, v)) < 1e-9), OWN))
        except ValueError:
            pass
        self.calc()

    def set_camera(self, k, c):
        q = {}
        set_cam(q, k, c)
        for n, v in q.items():
            self.write(n, v)

    def on_cam_pick(self, k):
        n = self.cam[k - 1].get()
        if n != OWN:
            self.set_camera(k, thesis_cam(CAMS.index(n) + 1))
        self.calc()

    def on_cam(self, k):
        self.cam[k - 1].set(OWN)
        self.calc()

    def on_aim(self, k):
        try:
            a = aim([self.value(f"c{k}{c}") for c in "xyz"], MID_AIR)
        except ValueError as e:
            return self.say(str(e), BALL)
        self.write(f"yaw{k}", a[0])
        self.write(f"pitch{k}", a[1])
        self.on_cam(k)

    def on_seed(self):
        self.write("seed", self.p["seed"] % 999999 + 1)
        self.calc()

    def on_reset(self):
        self.kind.set(next(iter(PITCHES)))
        self.fps.set("120")
        self.sync.set(0)
        self.plane.current(0)
        for k in (0, 1):
            self.cam[k].set(CAMS[k])
        self.saved = [None, None]
        self.fill(defaults())
        self.calc()

    # ---------------------------------------------------------------- 計算
    def calc(self):
        self.pause()
        self.stop.set()
        try:
            p = {k: self.value(k) for k in self.entry}
            p.update(seed=int(p["seed"]), fps=float(self.fps.get()), sync=self.sync.get(), yp=[Y_MID, Y_PLATE][self.plane.current()])
            for e, *_ in self.entry.values():
                e.used = e.get()
            t = time.perf_counter()
            r = run_case(p)
            r.ms = 1000 * (time.perf_counter() - t)
        except ValueError as e:
            s = str(e)
            tip = "。請調整攝影機方向、焦距或每秒張數。" if "太少" in s else "。請增加影像點或移動攝影機。" if "正定" in s else "。"
            self.say(s + tip, BALL)
            for q in self.vals + [self.margin]:     # 保留上一次結果並變暗
                q.configure(fg=SUB)
            return
        self.p, self.r = p, r
        self.fresh.clear()
        self.numbers()
        self.draw_zone()
        self.refresh()
        a = view_angle(*r.cams)
        if p["sync"] and r.dt_sd > 1e-3:
            self.say(f"這組機位難以決定時間差（標準差 {1000 * r.dt_sd:.1f} ms），請改用夾角較小的機位。")
        elif not p["sync"] and p["dt"]:
            self.say("兩機不同步時，請勾選「一起求時間差」，否則進壘點會有偏差。")
        elif a < 8:
            self.say(f"兩機夾角只有 {a:.0f} 度，進壘誤差會放大。")
        else:
            self.say("")

    def say(self, s, fg=YES):
        self.msg.configure(text=s, fg=fg)

    def numbers(self):
        r, X, f = self.r, 100 * self.r.p, self.r.fit
        v = [f"{3.6 * math.sqrt(r.v @ r.v):.1f}", f"{X[0]:.2f}   {X[2]:.2f}", f"{100 * r.sd[0]:.2f}   {100 * r.sd[1]:.2f}",
             f"{1000 * f.dt:.2f} ± {1000 * r.dt_sd:.2f}" if self.p["sync"] else "未求", f"{f.cond:.1f}", f"{f.it}", f"{f.m // 2}", f"{r.ms:.0f}"]
        for q, s in zip(self.vals, v):
            q.configure(text=s, fg=TEXT, font=self.font(20, NUM if s.isascii() or "±" in s else ZH))
        self.verdict.configure(text=r.call, bg={"好球": YES, "壞球": NO}.get(r.call, TEXT), width=8 if len(r.call) > 2 else 5, font=self.font(15 if len(r.call) > 2 else 21, ZH, "bold"))
        self.margin.configure(text=f"{'壓線' if r.m >= 0 else '離邊緣'} {100 * abs(r.m):.2f} cm", fg=TEXT)
        self.two.configure(text=f"2 倍標準差 {200 * r.s:.2f} cm")
        d = 100 * (r.p - r.true)
        self.err.configure(text=f"與模擬真值差　x {d[0]:.2f}　z {d[2]:.2f} cm")

    # ---------------------------------------------------------------- 中間分頁
    def build_middle(self):
        m = tk.Frame(self.root, bg=BG, padx=self.px(14), pady=self.px(8))
        m.grid(row=0, column=1, sticky="nsew")
        m.columnconfigure(0, weight=1)
        m.rowconfigure(1, weight=1)
        bar = tk.Frame(m, bg=BG)
        bar.grid(row=0, column=0, sticky="w", pady=(0, self.px(6)))
        self.tabs, self.pages = [], []
        for i, n in enumerate(("球路", "影像", "比較", "說明")):
            b = self.button(bar, n, lambda i=i: self.show(i))
            b.configure(width=6)
            b.grid(row=0, column=i, padx=(0, self.px(4)))
            self.tabs.append(b)
            g = tk.Frame(m, bg=BG)
            g.grid(row=1, column=0, sticky="nsew")
            self.pages.append(g)
        for g, f in zip(self.pages, (self.build_path, self.build_image, self.build_compare, self.build_help)):
            f(g)

    def show(self, i):
        self.page = i
        for k, b in enumerate(self.tabs):
            b.configure(bg=INPUT if k == i else BG, fg=TEXT if k == i else SUB, highlightbackground=TEXT if k == i else BG)
        self.pages[i].tkraise()
        self.refresh()

    def refresh(self):
        if self.r is None or self.page in self.fresh:
            return
        self.fresh.add(self.page)
        (self.draw_path, self.draw_image, self.draw_compare, lambda: None)[self.page]()

    # 分頁一：球路
    def build_path(self, g):
        g.columnconfigure(1, weight=1)
        g.rowconfigure(0, weight=1)
        self.fig1, self.c1 = self.canvas(g, row=0, column=0, columnspan=4)
        self.play_btn = self.button(g, "播放", self.on_play)
        self.play_btn.grid(row=1, column=0)
        self.pos = ttk.Scale(g, from_=0, to=1, value=1, command=lambda v: self.set_time(float(v)))
        self.pos.grid(row=1, column=1, sticky="ew", padx=self.px(10))
        self.clock = self.label(g, "", 13, TEXT, width=20)
        self.clock.grid(row=1, column=2)
        self.rate = self.combo(g, ["0.05 倍速", "0.1 倍速", "0.25 倍速", "1 倍速"], lambda: None, 8)
        self.rate.current(1)
        self.rate.grid(row=1, column=3)

    def draw_path(self):
        r, yp = self.r, self.p["yp"]
        t = np.linspace(0, r.t, 160)
        X, Y = position(r.fit, t), sample(r.X, r.V, r.h, t)
        C = np.array([c.C for c in r.cams])
        self.fig1.clear()
        A = self.fig1.subplots(2, 1, gridspec_kw=dict(height_ratios=[1.15, 1], left=.075, right=.985, top=.95, bottom=.085, hspace=.24))
        yl = min(C[:, 1].min(), 0) - 1.5, max(C[:, 1].max(), self.p["y0"]) + 1.5
        self.moving = []
        for a, c, name in zip(A, (0, 2), ("俯視", "側視")):
            v = np.concatenate([X[:, c], C[:, c], [0]])
            lo, hi = v.min(), v.max()
            m = max(.4, .08 * (hi - lo))
            a.set(xlim=yl, ylim=(0 if c else lo - m, hi + m), title=name, ylabel="xz"[c // 2] + " (m)")
            a.axvline(yp, ls=":", c=SUB, lw=1)
            for k in (0, 1):
                a.plot(C[k, 1], C[k, c], MARK[k], ms=9, c=CAM[k], label="攝影機" + NTH[k], ls="none", zorder=4)
            a.plot(X[:, 1], X[:, c], c=BALL, lw=2.4, label="求得球路")
            a.plot(Y[:, 1], Y[:, c], "--", c=TEXT, lw=1, label="模擬真值")
            self.moving.append((c, [a.plot([], [], c=CAM[k], lw=1, animated=True)[0] for k in (0, 1)], a.plot([], [], "o", ms=8, c=BALL, mec=TEXT, animated=True)[0]))
        A[0].legend(ncol=4, loc="upper right")
        A[1].set_xlabel(f"y (m)　量測平面在 {yp:.3f} m，出手點在右側")
        self.c1.draw()
        self.back = self.c1.copy_from_bbox(self.fig1.bbox)
        self.c1.get_tk_widget().bind("<Configure>", self.resized, add="+") if not hasattr(self, "bound") else None
        self.bound = True
        self.set_time(1)

    def resized(self, _):
        # 視窗改變大小後，底圖要重新擷取
        self.root.after(80, lambda: self.page == 0 and self.r and (self.c1.draw(), setattr(self, "back", self.c1.copy_from_bbox(self.fig1.bbox)), self.set_time(self.now)))

    def set_time(self, s):
        if self.r is None or not hasattr(self, "moving"):
            return
        self.now = min(max(s, 0), 1)
        X = position(self.r.fit, self.now * self.r.t)[0]
        self.c1.restore_region(self.back)
        for c, rays, ball in self.moving:
            for q, cam in zip(rays, self.r.cams):
                q.set_data([cam.C[1], X[1]], [cam.C[c], X[c]])
                q.axes.draw_artist(q)
            ball.set_data([X[1]], [X[c]])
            ball.axes.draw_artist(ball)
        self.c1.blit(self.fig1.bbox)
        self.clock.configure(text=f"{1000 * self.now * self.r.t:.0f} ms　離板 {X[1]:.2f} m")

    def on_play(self):
        if self.playing:
            return self.pause()
        if self.r is None:
            return
        self.play_btn.configure(text="停止")
        t0, rate = time.perf_counter(), float(self.rate.get().split()[0])

        def step():
            s = (time.perf_counter() - t0) * rate / self.r.t
            self.pos.set(min(s, 1))                 # 會連帶呼叫 set_time
            self.playing = self.root.after(16, step) if s < 1 else self.pause()
        self.playing = self.root.after(1, step)

    def pause(self):
        if self.playing:
            self.root.after_cancel(self.playing)
        self.playing = None
        if hasattr(self, "play_btn"):
            self.play_btn.configure(text="播放")

    # 分頁二：影像
    def build_image(self, g):
        g.columnconfigure(0, weight=1)
        g.rowconfigure(0, weight=1)
        self.fig2, self.c2 = self.canvas(g, row=0, column=0)

    def draw_image(self):
        r = self.r
        self.fig2.clear()
        A = self.fig2.subplots(2, 2, gridspec_kw=dict(height_ratios=[1.1, 1], left=.1, right=.985, top=.94, bottom=.085, hspace=.33, wspace=.3))
        for k in (0, 1):
            cam, t, uv = r.obs[k]
            q = cam.project(position(r.fit, np.linspace(0, r.t, 200) + (r.fit.dt if k else 0)))
            a = A[0, k]
            a.plot(*q.T, c=BALL, lw=1.4, label="求得球路的投影")
            a.plot(*uv.T, MARK[k], ms=3.5, c=CAM[k], ls="none", label="影像點")
            z = np.vstack([q, uv])                  # 只畫球路附近，否則球路在 1920 x 1080 的畫面中太小
            c, w = (z.max(0) + z.min(0)) / 2, max(*(np.ptp(z, 0) * [.6, 1.05]), 60)
            a.set(xlim=(c[0] - w, c[0] + w), ylim=(c[1] + w * 9 / 16, c[1] - w * 9 / 16), aspect="equal", xlabel="u (像素)", ylabel="v (像素)", title=f"攝影機{NTH[k]}　採用 {len(t)} 點")
            a.spines[["top", "right"]].set_visible(True)
            a.legend(loc="best")
            e, s, b = r.fit.res[k], r.fit.sigma, A[1, k]
            b.vlines(1000 * t, 0, e[:, 0], color=CAM[k], lw=1)
            b.plot(1000 * t, e[:, 0], "o", ms=3, c=CAM[k], label="水平")
            b.plot(1000 * t, e[:, 1], "x", ms=4.5, c=TEXT, label="垂直")
            for q in (-2, 2):
                b.axhline(q * s, ls="--", c=SUB, lw=.9)
            m = max(3.2 * s, 1.1 * abs(e).max(), 1e-3)
            b.set(ylim=(-m, 1.45 * m), xlabel="時間 (ms)", ylabel="影像殘差 (像素)", title=f"標準誤差 {s:.3f} 像素，虛線 ±2 倍")
            b.legend(ncol=2, loc="upper right")
        self.c2.draw()

    # 分頁三：比較
    def build_compare(self, g):
        for i in (0, 1):
            g.columnconfigure(i, weight=1, uniform="c")
        g.rowconfigure(3, weight=1)
        self.label(g, "同一組影像，三種方法的進壘點", 14, TEXT).grid(row=0, column=0, sticky="w")
        q = tk.Frame(g, bg=BG)
        q.grid(row=0, column=1, sticky="ew", padx=(self.px(12), 0))
        q.columnconfigure(0, weight=1)
        self.label(q, "兩組設定並列", 14, TEXT).grid(row=0, column=0, sticky="w")
        self.button(q, "存成甲", lambda: self.store(0)).grid(row=0, column=1, padx=self.px(6))
        self.button(q, "存成乙", lambda: self.store(1)).grid(row=0, column=2)
        self.tab_m, self.tab_s = tk.Frame(g, bg=BG), tk.Frame(g, bg=BG)
        self.tab_m.grid(row=1, column=0, sticky="new", pady=self.px(6))
        self.tab_s.grid(row=1, column=1, sticky="new", padx=(self.px(12), 0), pady=self.px(6))
        q = tk.Frame(g, bg=BG)
        q.grid(row=2, column=0, sticky="ew")
        q.columnconfigure(0, weight=1)
        self.mc_text = self.label(q, "重複模擬：每次換一組雜訊", 13)
        self.mc_text.grid(row=0, column=0, sticky="w")
        self.many = self.button(q, "模擬 200 次", self.on_many)
        self.many.grid(row=0, column=1)
        q = tk.Frame(g, bg=BG)
        q.grid(row=2, column=1, sticky="ew", padx=(self.px(12), 0))
        q.columnconfigure(0, weight=1)
        self.label(q, "參數掃描：預測標準差", 13).grid(row=0, column=0, sticky="w")
        self.what = self.combo(q, ["兩機夾角", "每秒張數", "影像雜訊"], self.sweep, 10)
        self.what.grid(row=0, column=1)
        self.fig3, self.c3 = self.canvas(g, row=3, column=0)
        self.fig4, self.c4 = self.canvas(g, row=3, column=1)
        self.foot3 = self.label(g, "", 13)
        self.foot3.grid(row=4, column=0, columnspan=2, sticky="w")

    def table(self, frame, rows):
        for q in frame.winfo_children():
            q.destroy()
        for i, row in enumerate(rows):
            for j, s in enumerate(row):
                frame.columnconfigure(j, weight=1)
                self.label(frame, s, 13, TEXT if i else SUB, name=NUM if s.isascii() else ZH, anchor="w" if j == 0 else "e").grid(row=2 * i, column=j, sticky="ew", pady=self.px(3))
            tk.Frame(frame, bg=LINE, height=1).grid(row=2 * i + 1, column=0, columnspan=len(row), sticky="ew")

    def summary(self):
        r = self.r
        n = "＋".join(q.get().replace("論文攝影機 ", "") for q in self.cam)
        return [f"{n}，{view_angle(*r.cams):.0f} 度", f"{100 * math.hypot(*r.sd):.2f}", f"{r.fit.cond:.0f}", r.call]

    def store(self, i):
        if self.r:
            self.saved[i] = (100 * self.r.p, self.summary())
            self.draw_zone()
            self.fresh.discard(2)
            self.refresh()

    def draw_compare(self):
        r, rows = self.r, [("方法", "誤差 x", "誤差 z", "距離 cm")]
        for n, q in (("本法", r.p), ("等加速度模型", r.const), ("逐格定位＋二次迴歸", r.tri)):
            d = 100 * (q - r.true)
            rows.append((n, f"{d[0]:.2f}", f"{d[2]:.2f}", f"{math.hypot(d[0], d[2]):.2f}"))
        self.table(self.tab_m, rows)
        self.table(self.tab_s, [("", "機位", "標準差 cm", "條件數", "判定"), ("目前", *self.summary())]
                   + [(n, *(s[1] if s else ("未儲存", "-", "-", "-"))) for n, s in zip("甲乙", self.saved)])
        self.fig3.clear()
        self.foot3.configure(text="")
        self.c3.draw()
        self.sweep()

    def work(self, job, done):
        # 較久的計算放到另一個執行緒，畫面才不會卡住；新的計算開始時，舊的會停下來
        self.stop.set()
        self.stop = stop = threading.Event()

        def run():
            out = job(stop)
            if not stop.is_set():
                self.jobs.put(lambda: done(out))
        threading.Thread(target=run, daemon=True).start()

    def poll(self):
        while not self.jobs.empty():
            self.jobs.get()()
        self.root.after(60, self.poll)

    def on_many(self, n=200):
        if self.busy:
            self.stop.set()
            self.busy = False
            self.many.configure(text="模擬 200 次")
            return
        r, p = self.r, self.p
        self.busy = True
        self.many.configure(text="取消")

        def job(stop):
            E = []
            for i in range(n):
                if stop.is_set():
                    break
                obs = observe(r.X, r.V, r.h, r.cams, p["fps"], p["px"], p["dt"] / 1000, p["miss"] / 100, Rng(p["seed"] + 1 + i))
                try:
                    E.append([attempt(lambda: plate(fit(obs, aero_k(), sync=bool(p["sync"])), p["yp"])[1]), attempt(lambda: plate(fit(obs, aero_k(), "const"), p["yp"])[1]),
                              attempt(lambda: fit_triangulate(obs, 2, p["yp"])[1])])
                except ValueError:
                    pass
                if i % 5 == 4:
                    self.jobs.put(lambda i=i: self.mc_text.configure(text=f"已完成 {i + 1} / {n}"))
            return 100 * (np.array(E) - r.true)[:, :, [0, 2]]

        def done(E):
            self.busy = False
            self.many.configure(text="模擬 200 次")
            self.mc_text.configure(text=f"重複模擬：完成 {len(E)} 次")
            self.fig3.clear()
            a = self.fig3.add_axes([.17, .11, .8, .83])
            names = ("本法", "等加速度", "逐格定位")
            for i, m, c in ((2, "x", CAM[1]), (1, "^", SUB), (0, "o", BALL)):
                a.plot(E[:, i, 0], E[:, i, 1], m, ms=3.5, c=c, label=names[i], ls="none")
            q, s = np.linspace(0, 2 * np.pi, 73), 200 * np.array(r.sd)
            a.plot(s[0] * np.cos(q), s[1] * np.sin(q), c=TEXT, lw=1.2, label="本法 2 倍標準差")
            m = 1.1 * np.nanmax(abs(E))
            a.set(xlabel="x 誤差 (cm)", ylabel="z 誤差 (cm)", title="進壘誤差分布")
            a.set_xlim(-m, m, auto=True)            # 範圍可隨視窗比例調整
            a.set_ylim(-m, 1.45 * m, auto=True)
            a.set_aspect("equal", adjustable="datalim")
            a.legend(loc="upper center", ncol=2)
            self.c3.draw()
            self.rmse = [math.sqrt(np.nanmean((E[:, i]**2).sum(1))) for i in range(3)]
            self.foot3.configure(text="均方根誤差　" + "　".join(f"{n} {v:.2f} cm" for n, v in zip(names, self.rmse)))
        self.work(job, done)

    def sweep(self):
        k, r, p = self.what.current(), self.r, self.p
        if self.busy:
            self.on_many()

        def job(_):
            if k == 0:
                return best_angle(p, r)
            x = FPS if k == 1 else np.linspace(0, 5, 11)
            return x, [spread(p, r, **{("fps", "px")[k - 1]: v}) for v in x]

        def done(out):
            self.fig4.clear()
            a = self.fig4.add_axes([.15, .11, .82, .83])
            x, y = out[:2]
            a.plot(x, y, "-o" if k == 1 else "-", c=BALL, lw=2, ms=5, label="預測標準差")
            if k == 0:
                a.plot(out[2], out[3], "o", ms=8, c=YES, ls="none", label=f"黃金分割 {out[2]:.1f} 度，{out[4]} 次")
                a.legend(loc="upper center")
                self.best = out[2]
            if k == 1:
                a.set_xscale("log")
                a.set_xticks(FPS, [str(v) for v in FPS])
                a.minorticks_off()
            if k == 2:
                a.plot(p["px"], spread(p, r), "o", ms=8, c=YES)
            a.set(ylim=(0, 1.15 * np.nanmax(y) + 1e-9), xlabel=("兩機水平夾角 (度)", "每秒張數", "影像雜訊 (像素)")[k], ylabel="進壘點標準差 (cm)")
            self.c4.draw()
        self.work(job, done)

    # 分頁四：說明
    def build_help(self, g):
        for i, (a, b) in enumerate(HELP):
            self.label(g, a, 14).grid(row=i, column=0, sticky="nw", pady=self.px(6))
            self.label(g, b, 14, TEXT, justify="left", wraplength=self.px(640)).grid(row=i, column=1, sticky="nw", padx=self.px(16), pady=self.px(6))

    # ---------------------------------------------------------------- 右側進壘窗
    def build_right(self):
        g = tk.Frame(self.root, bg=BG, padx=self.px(12), pady=self.px(10), width=self.px(320))
        g.grid(row=0, column=2, sticky="ns")
        g.columnconfigure(1, weight=1, minsize=self.px(180))
        g.rowconfigure(1, weight=1)
        self.label(g, "進壘窗（捕手視角）", 15, TEXT).grid(row=0, column=0, columnspan=2, sticky="w")
        self.figz, self.cz = self.canvas(g, row=1, column=0, columnspan=2)
        self.label(g, "邊緣放大鏡（寬 8 cm）　白帶為正負 2 倍標準差").grid(row=2, column=0, columnspan=2, sticky="w")
        self.figl, self.cl = self.canvas(g, row=3, column=0, columnspan=2)
        self.cl.get_tk_widget().configure(height=self.px(160), width=self.px(296))
        self.verdict = tk.Label(g, width=5, bg=YES, fg=BG, font=self.font(21, ZH, "bold"), pady=self.px(4))
        self.verdict.grid(row=4, column=0, sticky="w", pady=self.px(8))
        self.margin = self.label(g, "", 17, TEXT)
        self.margin.grid(row=4, column=1, sticky="e")
        self.two = self.label(g, "", 13)
        self.two.grid(row=5, column=0, columnspan=2, sticky="e")
        self.err = self.label(g, "", 13)
        self.err.grid(row=6, column=0, columnspan=2, sticky="e")

    def draw_zone(self):
        r, X, T, R = self.r, 100 * self.r.p[[0, 2]], 100 * self.r.true[[0, 2]], 100 * RADIUS
        w, lo, hi = (100 * v for v in zone(self.p["height"]))
        g = np.array(margin_at(r.p[0], r.p[2], self.p["height"], True)[1])
        E = X - R * g                               # 球面最靠近好球帶的一點
        self.figz.clear()
        a = self.figz.add_axes([.12, .085, .86, .9])
        a.add_patch(Rectangle((-w, lo), 2 * w, hi - lo, fc=YES + "0D", ec=YES, lw=2))
        a.plot([-w, w], [0, 0], c=SUB, lw=3)
        a.add_patch(Circle(X, R, fc=BALL))
        a.add_patch(Circle(T, R, fill=False, ec=TEXT, ls="--", lw=1))
        for n, s in zip("甲乙", self.saved):
            if s:
                a.add_patch(Circle(s[0][[0, 2]], R, fill=False, ec=SUB, lw=1.2))
                a.text(s[0][0], s[0][2] + R + 2, n, color=SUB, ha="center")
        a.text(-w, hi + 2, f"{hi:.1f} cm", color=SUB)
        a.text(-w, lo - 5, f"{lo:.1f} cm", color=SUB)
        a.add_patch(Rectangle(E - [4, 2.1], 8, 4.2, fill=False, ec=TEXT, lw=.8))
        m = max(45, abs(X[0]) + 8)
        a.set(xlim=(-m, m), ylim=(min(0, X[1] - 6) - 3, max(hi + 12, X[1] + 8)))
        a.set_aspect("equal")
        self.cz.draw()
        self.figl.clear()
        b = self.figl.add_axes([.005, .01, .99, .98])
        b.add_patch(Rectangle((-w, lo), 2 * w, hi - lo, fc=YES + "1A", ec=YES, lw=2))
        b.add_patch(Circle(X, R, fc=BALL + "59", ec=BALL, lw=2))
        d, n = 200 * r.s * g, .28 * np.array([-g[1], g[0]])
        b.add_patch(Polygon([E - d - n, E + d - n, E + d + n, E - d + n], fc=TEXT + "D9"))
        b.plot([E[0] - n[0], E[0] + n[0]], [E[1] - n[1], E[1] + n[1]], c=BG, lw=1)
        b.set(xlim=(E[0] - 4, E[0] + 4), xticks=[], yticks=[])
        b.set_ylim(E[1] - 2.1, E[1] + 2.1, auto=True)
        b.set_aspect("equal", adjustable="datalim")
        b.spines[["top", "right"]].set_visible(True)
        self.cl.draw()

    # ---------------------------------------------------------------- 下方數值列
    def build_foot(self):
        g = tk.Frame(self.root, bg=PANEL, padx=self.px(18), pady=self.px(8))
        g.grid(row=1, column=1, columnspan=2, sticky="ew")
        self.vals = []
        for i, (n, w) in enumerate((("進壘球速 km/h", 10), ("進壘 x、z cm", 13), ("標準差 x、z cm", 13), ("時間差 ms", 12), ("條件數", 8), ("迭代", 6), ("影像點", 7), ("計算時間 ms", 9))):
            g.columnconfigure(i, weight=w, uniform="v")
            self.label(g, n).grid(row=0, column=i, sticky="w")
            q = self.label(g, "", 20 if WIN else 15, TEXT, name=NUM)
            q.grid(row=1, column=i, sticky="w")
            self.vals.append(q)

    def close(self):
        self.stop.set()
        self.root.destroy()


if __name__ == "__main__":
    try:
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except (AttributeError, OSError):
        pass
    window = tk.Tk()
    App(window)
    window.mainloop()
