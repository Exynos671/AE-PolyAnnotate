/*
 * Quantitative probe harness for PolyAnnotate.aex.
 *
 * Instead of writing a picture, this renders every scene and prints numbers +
 * an ASCII raster of the red line, so behaviour can be checked precisely
 * (including which arc-length span is actually visible).
 *
 * Usage: probe.exe <aex path> <time_scale>
 */
#define NOMINMAX
#include "AE_Effect.h"
#include "AE_EffectCB.h"
#include "AE_EffectVers.h"
#include "AE_Macros.h"
#include "AE_PluginData.h"
#include "Param_Utils.h"

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <vector>

/* must match plugin\AE_PolyAnnotate.cpp */
enum {
    T_INPUT = 0, T_COUNT,
    T_TOPIC_PTS, T_PT0, T_TOPIC_PTS_END = T_PT0 + 16,
    T_WEIGHT, T_COLOR, T_CORNER, T_JOIN, T_CAP, T_DOT, T_DOTSIZE,
    T_TOPIC_DASH, T_DASH, T_DASHLEN, T_DASHGAP, T_DASHOFF, T_TOPIC_DASH_END,
    T_HALO, T_HALOW, T_HALOCOLOR,
    T_TRANSPARENT,
    T_TOPIC_TRIM, T_TRIM, T_TRIMSTART, T_TRIMEND, T_TRIMOFFSET, T_TRIMDIR,
    T_TOPIC_TRIM_END,
    T_GROW, T_GROWDELAY, T_GROWDUR,
    T_NUM_PARAMS
};

typedef PF_Err (*EffectMainFn)(PF_Cmd, PF_InData*, PF_OutData*, PF_ParamDef*[],
                               PF_LayerDef*, void*);

static std::vector<PF_ParamDef> g_defs;
static std::vector<PF_ParamDef> g_defaults;
static PF_UtilCallbacks g_utils;

static void initUtils() {
    memset(&g_utils, 0, sizeof(g_utils));
    g_utils.ansi.atan = atan; g_utils.ansi.atan2 = atan2; g_utils.ansi.ceil = ceil;
    g_utils.ansi.cos = cos; g_utils.ansi.exp = exp; g_utils.ansi.fabs = fabs;
    g_utils.ansi.floor = floor; g_utils.ansi.fmod = fmod; g_utils.ansi.hypot = hypot;
    g_utils.ansi.log = log; g_utils.ansi.log10 = log10; g_utils.ansi.pow = pow;
    g_utils.ansi.sin = sin; g_utils.ansi.sqrt = sqrt; g_utils.ansi.tan = tan;
    g_utils.ansi.sprintf = sprintf; g_utils.ansi.strcpy = strcpy;
    g_utils.ansi.asin = asin; g_utils.ansi.acos = acos;
}
static PF_Err stub_add_param(PF_ProgPtr, PF_ParamIndex, PF_ParamDefPtr def) {
    g_defs.push_back(*def);
    return PF_Err_NONE;
}

static void setFloat(int i, double v) { g_defs[i - 1].u.fs_d.value = v; }
static void setCheck(int i, bool v)   { g_defs[i - 1].u.bd.value = v ? 1 : 0; }
static void setPopup(int i, int v)    { g_defs[i - 1].u.pd.value = v; }
static void setPoint(int i, double x, double y) {
    g_defs[i - 1].u.td.x_value = (PF_Fixed)(x * 65536.0);
    g_defs[i - 1].u.td.y_value = (PF_Fixed)(y * 65536.0);
}
static void setColor(int i, int r, int g, int b) {
    g_defs[i - 1].u.cd.value.red = (A_u_char)r;
    g_defs[i - 1].u.cd.value.green = (A_u_char)g;
    g_defs[i - 1].u.cd.value.blue = (A_u_char)b;
    g_defs[i - 1].u.cd.value.alpha = 255;
}

static const int W = 480, H = 270;
static std::vector<unsigned char> g_buf;   /* RGBA, PF_Pixel8 = A,R,G,B */
static PF_OutData g_out;
static PF_InData  g_in;
static PF_LayerDef g_output;
static PF_LayerDef g_inputLayer;
static PF_ParamDef  g_inputDef;
static PF_ParamDef* g_pp[T_NUM_PARAMS];

/* ---- measure how much of each straight segment of the polyline is inked ---- */
struct Seg { double ax, ay, bx, by; };
static std::vector<Seg> g_segs;

/* sample the middle of segment i at fraction t, return max "inked" amount */
static bool inkedAt(double x, double y) {
    int px = (int)(x + 0.5), py = (int)(y + 0.5);
    if (px < 0 || py < 0 || px >= W || py >= H) { return false; }
    const unsigned char* p = g_buf.data() + ((size_t)py * W + px) * 4;
    return p[1] > 40 || p[2] > 40 || p[3] > 40;   /* red or green channel */
}
static double segCoverage(const Seg& s, int n) {
    int hit = 0;
    for (int k = 0; k < n; ++k) {
        double t = (k + 0.5) / n;
        double x = s.ax + (s.bx - s.ax) * t;
        double y = s.ay + (s.by - s.ay) * t;
        if (inkedAt(x, y)) { ++hit; }
    }
    return (double)hit / n;
}
static void raster(const char* label) {
    printf("      raster %s\n", label);
    for (int ry = 0; ry < 34; ++ry) {
        printf("      |");
        for (int rx = 0; rx < 96; ++rx) {
            int x0 = rx * W / 96, x1 = (rx + 1) * W / 96;
            int y0 = ry * H / 34, y1 = (ry + 1) * H / 34;
            int hit = 0;
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    if (inkedAt((double)x, (double)y)) { ++hit; }
                }
            }
            printf("%c", hit > 2 ? '#' : (hit ? '+' : '.'));
        }
        printf("|\n");
    }
}

/* ---- scenes ------------------------------------------------------------- */

static PF_Err render(EffectMainFn fn, double time) {
    memset(g_buf.data(), 0, g_buf.size());
    memset(&g_inputLayer, 0, sizeof(g_inputLayer));
    g_inputLayer.data = (PF_PixelPtr)g_buf.data();
    g_inputLayer.rowbytes = W * 4;
    g_inputLayer.width = W;
    g_inputLayer.height = H;
    memset(&g_inputDef, 0, sizeof(g_inputDef));
    g_inputDef.u.ld = g_inputLayer;
    g_pp[T_INPUT] = &g_inputDef;

    memset(&g_output, 0, sizeof(g_output));
    g_output.data = (PF_PixelPtr)g_buf.data();
    g_output.rowbytes = W * 4;
    g_output.width = W;
    g_output.height = H;

    g_in.current_time = (A_long)(time * g_in.time_scale + 0.5);
    return fn(PF_Cmd_RENDER, &g_in, &g_out, g_pp, &g_output, NULL);
}

/* path with known, equal-length segments: (60,60) -> (240,60) -> (240,210) -> (420,210) */
static void pathZ() {
    g_defs = g_defaults;
    setFloat(T_COUNT, 4);
    setPoint(T_PT0 + 0, 60, 60);
    setPoint(T_PT0 + 1, 240, 60);
    setPoint(T_PT0 + 2, 240, 210);
    setPoint(T_PT0 + 3, 420, 210);
}
static void pathLine3() {  /* one straight 350px line, easiest to read */
    g_defs = g_defaults;
    setFloat(T_COUNT, 3);
    setPoint(T_PT0 + 0, 60, 135);
    setPoint(T_PT0 + 1, 240, 135);
    setPoint(T_PT0 + 2, 420, 135);
}

/* collect the polyline from the current point params */
static void collectSegs() {
    g_segs.clear();
    int count = (int)floor(g_defs[T_COUNT - 1].u.fs_d.value + 0.5);
    std::vector<double> xs, ys;
    for (int i = 0; i < count; ++i) {
        xs.push_back(g_defs[T_PT0 + i - 1].u.td.x_value / 65536.0);
        ys.push_back(g_defs[T_PT0 + i - 1].u.td.y_value / 65536.0);
    }
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
        Seg s; s.ax = xs[i]; s.ay = ys[i]; s.bx = xs[i + 1]; s.by = ys[i + 1];
        g_segs.push_back(s);
    }
}

static double SPAN = 0.0;

/* Along-path occupancy signature: N samples spread evenly over the whole
   polyline (by arc length), '#' = inked, '.' = empty.  This shows exactly
   which arc-length interval is visible, including wrapped/offset spans. */
#define SIG_N 40
static void signature(char* out) {
    int count = (int)floor(g_defs[T_COUNT - 1].u.fs_d.value + 0.5);
    std::vector<double> xs, ys;
    for (int i = 0; i < count; ++i) {
        xs.push_back(g_defs[T_PT0 + i - 1].u.td.x_value / 65536.0);
        ys.push_back(g_defs[T_PT0 + i - 1].u.td.y_value / 65536.0);
    }
    std::vector<double> len;
    double L = 0.0;
    for (size_t i = 0; i + 1 < xs.size(); ++i) {
        double dx = xs[i + 1] - xs[i], dy = ys[i + 1] - ys[i];
        double l = sqrt(dx * dx + dy * dy);
        len.push_back(l); L += l;
    }
    for (int k = 0; k < SIG_N; ++k) {
        double target = L * (k + 0.5) / SIG_N, acc = 0.0, x = 0, y = 0;
        for (size_t i = 0; i < len.size(); ++i) {
            if (acc + len[i] >= target || i + 1 == len.size()) {
                double t = len[i] > 1e-9 ? (target - acc) / len[i] : 0.0;
                if (t < 0) t = 0; if (t > 1) t = 1;
                x = xs[i] + (xs[i + 1] - xs[i]) * t;
                y = ys[i] + (ys[i + 1] - ys[i]) * t;
                break;
            }
            acc += len[i];
        }
        out[k] = inkedAt(x, y) ? '#' : '.';
    }
    out[SIG_N] = '\0';
}

static void report(EffectMainFn fn, const char* name, double time) {
    (void)fn;
    collectSegs();
    double sum = 0.0;
    char sig[SIG_N + 1];
    signature(sig);
    printf("  %-44s t=%5.2f  [%s] ", name, time, sig);
    for (size_t i = 0; i < g_segs.size(); ++i) {
        double c = segCoverage(g_segs[i], 60);
        sum += c;
        printf("S%u=%.2f ", (unsigned)(i + 1), c);
    }
    if (!g_segs.empty()) { sum /= (double)g_segs.size(); }
    SPAN = sum;
    printf(" span=%.3f\n", sum);
}

int main(int argc, char** argv) {
    setvbuf(stdout, NULL, _IONBF, 0);
    if (argc < 2) { printf("usage: probe.exe <aex> [time_scale]\n"); return 2; }
    HMODULE h = LoadLibraryA(argv[1]);
    if (!h) { printf("LoadLibrary failed: %lu\n", GetLastError()); return 3; }
    EffectMainFn fn = (EffectMainFn)GetProcAddress(h, "EffectMain");
    if (!fn) { printf("no EffectMain\n"); return 4; }

    memset(&g_in, 0, sizeof(g_in));
    memset(&g_out, 0, sizeof(g_out));
    initUtils();
    g_in.utils = &g_utils;
    g_in.inter.add_param = stub_add_param;
    g_in.time_scale = (argc > 2) ? (A_u_long)atoi(argv[2]) : 30;
    g_in.current_time = 0;

    PF_Err e = fn(PF_Cmd_GLOBAL_SETUP, &g_in, &g_out, NULL, NULL, NULL);
    if (e) { printf("GLOBAL_SETUP %d\n", (int)e); return 5; }
    memset(&g_out, 0, sizeof(g_out));
    e = fn(PF_Cmd_PARAMS_SETUP, &g_in, &g_out, NULL, NULL, NULL);
    if (e) { printf("PARAMS_SETUP %d\n", (int)e); return 5; }
    if ((int)g_defs.size() != T_NUM_PARAMS - 1) {
        printf("param count mismatch: %d\n", (int)g_defs.size());
        return 5;
    }
    for (int i = 1; i < T_NUM_PARAMS; ++i) { g_pp[i] = &g_defs[i - 1]; }
    g_defaults = g_defs;
    g_buf.assign((size_t)W * H * 4, 0);

    bool showRaster = (argc > 3);

    /* ---------------- A. trim end sweep on a straight 3-vertex line -------- */
    printf("\n== A. 修剪 sweep: 直线, 起点 0, 终点 = E, 偏移 = 0 ==\n");
    {
        const double Es[] = { 0, 25, 50, 75, 99, 100 };
        for (int k = 0; k < 6; ++k) {
            pathLine3();
            setCheck(T_TRIM, true);
            setFloat(T_TRIMSTART, 0);
            setFloat(T_TRIMEND, Es[k]);
            render(fn, 0.0);
            char nm[64]; snprintf(nm, sizeof(nm), "E=%.0f", Es[k]);
            report(fn, nm, 0.0);
            if (showRaster && (Es[k] == 99 || Es[k] == 100)) { raster(nm); }
        }
    }

    /* ---------------- B. degenerate interval: end <= start ----------------- */
    printf("\n== B. 退化区间：终点 == 起点 / 终点 < 起点（应当什么都不画）==\n");
    {
        for (int k = 0; k < 3; ++k) {
            pathLine3();
            setCheck(T_TRIM, true);
            setFloat(T_TRIMSTART, k == 0 ? 30 : (k == 1 ? 30 : 70));
            setFloat(T_TRIMEND,   k == 0 ? 30 : (k == 1 ? 10 : 20));
            render(fn, 0.0);
            char nm[64];
            snprintf(nm, sizeof(nm), "S=%.0f E=%.0f", k == 0 ? 30.0 : (k == 1 ? 30.0 : 70.0),
                     k == 0 ? 30.0 : (k == 1 ? 10.0 : 20.0));
            report(fn, nm, 0.0);
        }
    }

    /* ---------------- C. the reported bug: end dragged up to 100 ----------- */
    printf("\n== C. 起点 S / 终点 100（『拖到 100 就变回完整未修剪路径』的回归测试）==\n");
    printf("      长度必须是 100 - S：S=0 才是整条，S>0 只能是剩下那一段\n");
    {
        const double Ss[] = { 0, 10, 25, 50, 70, 90, 100 };
        for (int k = 0; k < 7; ++k) {
            pathLine3();
            setCheck(T_TRIM, true);
            setFloat(T_TRIMSTART, Ss[k]);
            setFloat(T_TRIMEND, 100);
            setFloat(T_TRIMOFFSET, 0);
            render(fn, 0.0);
            char nm[64]; snprintf(nm, sizeof(nm), "S=%.0f E=100", Ss[k]);
            report(fn, nm, 0.0);
            if (showRaster && Ss[k] == 50) { raster(nm); }
        }
    }

    /* ---------------- D. end exactly 100 with offset ---------------------- */
    printf("\n== D. 起点 0 / 终点 100 / 偏移 O（整条路径，偏移不影响结果）==\n");
    {
        const double Os[] = { 0, 25, 40, 90, 100 };
        for (int k = 0; k < 5; ++k) {
            pathZ();
            setCheck(T_TRIM, true);
            setFloat(T_TRIMSTART, 0);
            setFloat(T_TRIMEND, 100);
            setFloat(T_TRIMOFFSET, Os[k]);
            render(fn, 0.0);
            char nm[64]; snprintf(nm, sizeof(nm), "Z: E=100 O=%.0f", Os[k]);
            report(fn, nm, 0.0);
        }
    }

    /* ---------------- E. partial span + offset wraps ---------------------- */
    printf("\n== E. 起点 10 / 终点 70 / 偏移 O（区间沿 Z 路径平移并绕回）==\n");
    {
        const double Os[] = { 0, 20, 50, 80, 100 };
        for (int k = 0; k < 5; ++k) {
            pathZ();
            setCheck(T_TRIM, true);
            setFloat(T_TRIMSTART, 10);
            setFloat(T_TRIMEND, 70);
            setFloat(T_TRIMOFFSET, Os[k]);
            render(fn, 0.0);
            char nm[64]; snprintf(nm, sizeof(nm), "Z: S=10 E=70 O=%.0f", Os[k]);
            report(fn, nm, 0.0);
        }
    }

    /* ---------------- F. auto grow over time ------------------------------ */
    printf("\n== F. 自动生长：延迟 0.5s, 时长 1.5s, 不同图层时间 ==\n");
    {
        const double ts[] = { 0.0, 0.5, 0.75, 1.0, 1.25, 1.5, 2.0, 2.5 };
        for (int k = 0; k < 8; ++k) {
            pathLine3();
            setCheck(T_GROW, true);
            setFloat(T_GROWDELAY, 0.5);
            setFloat(T_GROWDUR, 1.5);
            render(fn, ts[k]);
            char nm[64]; snprintf(nm, sizeof(nm), "grow delay=0.5 dur=1.5");
            report(fn, nm, ts[k]);
            if (showRaster && (ts[k] == 0.0 || ts[k] == 0.5 || ts[k] == 1.25)) { raster("grow"); }
        }
    }

    /* ---------------- G. grow vs manual trim interaction ------------------ */
    printf("\n== G. 自动生长 与 手动修剪 同时设置（生长应当接管）==\n");
    {
        pathLine3();
        setCheck(T_TRIM, true);
        setFloat(T_TRIMSTART, 20);
        setFloat(T_TRIMEND, 40);
        setCheck(T_GROW, true);
        setFloat(T_GROWDELAY, 0);
        setFloat(T_GROWDUR, 1.0);
        render(fn, 0.5);
        report(fn, "trim20-40 + grow(0,1) t=0.5", 0.5);
        render(fn, 0.0);
        report(fn, "trim20-40 + grow(0,1) t=0.0", 0.0);
    }

    /* ---------------- H. grow with negative/late time --------------------- */
    printf("\n== H. 自动生长 在图层时间 0（AE 常见：图层从 0 开始）==\n");
    {
        pathLine3();
        setCheck(T_GROW, true);
        setFloat(T_GROWDELAY, 0);
        setFloat(T_GROWDUR, 1.5);
        for (int k = 0; k < 4; ++k) {
            double t = k * 0.5;
            render(fn, t);
            report(fn, "grow(0,1.5)", t);
        }
    }

    /* ---------------- I. reverse direction -------------------------------- */
    printf("\n== I. 修剪方向 = 从尾到头, 起点 0 终点 50 ==\n");
    {
        pathLine3();
        setCheck(T_TRIM, true);
        setFloat(T_TRIMSTART, 0);
        setFloat(T_TRIMEND, 50);
        setPopup(T_TRIMDIR, 2);
        render(fn, 0.0);
        report(fn, "reverse E=50", 0.0);
    }

    printf("\n");
    FreeLibrary(h);
    return 0;
}
